// hsm_usb_host.cpp
//
// Implementation notes :
//
// The ESP-IDF USB host stack is asynchronous and event-driven. We wrap
// it in a small synchronous facade to keep the rest of the firmware
// simple. The wrapping costs us :
//   - 2 FreeRTOS tasks (daemon + client),
//   - 1 binary semaphore per pending transfer,
//   - 1 mutex serialising exchange() calls.
//
// Lifecycle :
//   begin() -> usb_host_install() -> create daemon task -> create
//   client task. From this point on, hot-plug is handled automatically
//   by the client task : when an HSM token shows up, it claims the
//   interface and stores its dev_hdl. On disconnect it releases and
//   clears.
//
// Caveats :
//   - We assume the token has exactly one HID interface with one IN
//     and one OUT interrupt endpoint. This matches the Rust firmware's
//     HID report descriptor.
//   - We poll the config descriptor at claim time to find the actual
//     endpoint addresses, instead of hard-coding 0x81 / 0x01. This is
//     more robust if the firmware ever changes endpoint numbers.
//   - Transfers are allocated once and reused, to avoid heap thrash.

#include "hsm_usb_host.h"

#include <Arduino.h>
#include <cstring>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "usb/usb_host.h"
#include "esp_err.h"
#include "esp_log.h"

namespace hsm
{
    namespace
    {
        static const char* TAG = "hsm_usb";

        // ---- Module state ------------------------------------------------

        // USB host client handle. Created in begin().

        static usb_host_client_handle_t s_client = nullptr;

        // Current device : valid when s_connected == true.

        static usb_device_handle_t s_dev_hdl = nullptr;
        static uint8_t s_dev_addr = 0;
        static uint8_t s_intf_num = 0;
        static uint8_t s_ep_in_addr = 0;     // typically 0x81
        static uint8_t s_ep_out_addr = 0;    // typically 0x01
        static uint16_t s_ep_in_mps = 0;
        static uint16_t s_ep_out_mps = 0;
        static volatile bool s_connected = false;

        // Pre-allocated transfers. Re-used for every exchange() call.

        static usb_transfer_t* s_xfer_in = nullptr;
        static usb_transfer_t* s_xfer_out = nullptr;

        // Per-transfer completion semaphores.

        static SemaphoreHandle_t s_sem_in = nullptr;
        static SemaphoreHandle_t s_sem_out = nullptr;

        // Mutex serialising exchange() calls. Only one outstanding
        // OUT+IN pair at a time.

        static SemaphoreHandle_t s_exchange_mutex = nullptr;

        // Task handles, kept for potential cleanup. The hackathon code
        // never tears down the stack, so we just keep them around.

        static TaskHandle_t s_daemon_task = nullptr;
        static TaskHandle_t s_client_task = nullptr;

        // ---- Forward declarations ---------------------------------------

        static void daemon_task(void* arg);
        static void client_task(void* arg);
        static void client_event_cb(const usb_host_client_event_msg_t* msg, void* arg);
        static void on_transfer_in(usb_transfer_t* t);
        static void on_transfer_out(usb_transfer_t* t);
        static bool open_and_claim_device(uint8_t addr);
        static void release_and_close_device();

        // ---- Daemon task -------------------------------------------------
        //
        // Pumps the host library event loop. Required by the stack ;
        // without it, no enumeration, no transfer completion.

        static void daemon_task(void* arg)
        {
            (void)arg;
            ESP_LOGI(TAG, "daemon task started");
            for (;;)
            {
                uint32_t event_flags = 0;
                esp_err_t err = usb_host_lib_handle_events(portMAX_DELAY, &event_flags);
                if (err != ESP_OK && err != ESP_ERR_TIMEOUT)
                {
                    ESP_LOGW(TAG, "lib_handle_events err=%d", (int)err);
                }
                // ESP-IDF signals two flags we might react to :
                //   USB_HOST_LIB_EVENT_FLAGS_NO_CLIENTS  -> nothing to do for us
                //   USB_HOST_LIB_EVENT_FLAGS_ALL_FREE    -> safe to uninstall
                // We never uninstall in the hackathon scope, so we just
                // ignore these and loop.
                (void)event_flags;
            }
        }

        // ---- Client task -------------------------------------------------
        //
        // Pumps the client event loop. Receives NEW_DEV / DEV_GONE
        // callbacks via client_event_cb().

        static void client_task(void* arg)
        {
            (void)arg;
            ESP_LOGI(TAG, "client task started");
            for (;;)
            {
                esp_err_t err = usb_host_client_handle_events(s_client, portMAX_DELAY);
                if (err != ESP_OK && err != ESP_ERR_TIMEOUT)
                {
                    ESP_LOGW(TAG, "client_handle_events err=%d", (int)err);
                }
            }
        }

        // ---- Event callback ---------------------------------------------

        static void client_event_cb(const usb_host_client_event_msg_t* msg, void* arg)
        {
            (void)arg;
            switch (msg->event)
            {
                case USB_HOST_CLIENT_EVENT_NEW_DEV:
                {
                    const uint8_t addr = msg->new_dev.address;
                    ESP_LOGI(TAG, "NEW_DEV addr=%u", (unsigned)addr);
                    if (s_connected)
                    {
                        ESP_LOGW(TAG, "already have a device, ignoring");
                        break;
                    }
                    if (!open_and_claim_device(addr))
                    {
                        ESP_LOGI(TAG, "device addr=%u is not an HSM token, ignoring",
                                 (unsigned)addr);
                    }
                    break;
                }
                case USB_HOST_CLIENT_EVENT_DEV_GONE:
                {
                    ESP_LOGI(TAG, "DEV_GONE");
                    release_and_close_device();
                    break;
                }
                default:
                {
                    ESP_LOGD(TAG, "client event %d", (int)msg->event);
                    break;
                }
            }
        }

        // ---- Open / claim ------------------------------------------------
        //
        // Called when a new device shows up. We open it, read its device
        // descriptor, check VID/PID, walk the configuration descriptor to
        // find the HID interface and its IN/OUT interrupt endpoints, then
        // claim the interface.
        //
        // Returns true if the device matched and the claim succeeded.
        // On false, the device is left closed and we ignore it.

        static bool open_and_claim_device(uint8_t addr)
        {
            usb_device_handle_t dev = nullptr;
            esp_err_t err = usb_host_device_open(s_client, addr, &dev);
            if (err != ESP_OK)
            {
                ESP_LOGW(TAG, "device_open(%u) err=%d", (unsigned)addr, (int)err);
                return false;
            }

            // Read the device descriptor : check VID/PID.

            const usb_device_desc_t* dd = nullptr;
            err = usb_host_get_device_descriptor(dev, &dd);
            if (err != ESP_OK || dd == nullptr)
            {
                ESP_LOGW(TAG, "get_device_descriptor err=%d", (int)err);
                usb_host_device_close(s_client, dev);
                return false;
            }
            ESP_LOGI(TAG, "vid=0x%04X pid=0x%04X",
                     (unsigned)dd->idVendor, (unsigned)dd->idProduct);
            if (dd->idVendor != HSM_USB_VID || dd->idProduct != HSM_USB_PID)
            {
                usb_host_device_close(s_client, dev);
                return false;
            }

            // Walk the active configuration descriptor to find the HID
            // interface and its interrupt endpoints. We accept any
            // interface number ; we just need one IN and one OUT
            // interrupt endpoint.

            const usb_config_desc_t* cd = nullptr;
            err = usb_host_get_active_config_descriptor(dev, &cd);
            if (err != ESP_OK || cd == nullptr)
            {
                ESP_LOGW(TAG, "get_active_config_descriptor err=%d", (int)err);
                usb_host_device_close(s_client, dev);
                return false;
            }

            int found_intf = -1;
            uint8_t ep_in = 0;
            uint8_t ep_out = 0;
            uint16_t mps_in = 0;
            uint16_t mps_out = 0;

            // The configuration descriptor is a flat byte stream :
            // [config_desc][intf_desc][hid_desc?][ep_desc][ep_desc]...
            // We walk it manually because usb_parse_next_descriptor is
            // simpler to use as a memcpy-style scan here.

            const uint8_t* p = reinterpret_cast<const uint8_t*>(cd);
            const uint8_t* end = p + cd->wTotalLength;
            int current_intf = -1;

            while (p + 2 <= end)
            {
                const uint8_t blen = p[0];
                const uint8_t btype = p[1];
                if (blen < 2 || p + blen > end)
                {
                    break;
                }
                // USB2.0 standard descriptor types and bmAttributes
                // values are used directly to avoid depending on macro
                // names that vary between ESP-IDF versions.
                //   0x04 = INTERFACE descriptor
                //   0x05 = ENDPOINT descriptor
                //   bmAttributes & 0x03 == 0x03 -> Interrupt transfer
                //   bEndpointAddress & 0x80     -> IN direction

                if (btype == 0x04)   // INTERFACE
                {
                    const usb_intf_desc_t* id =
                        reinterpret_cast<const usb_intf_desc_t*>(p);
                    current_intf = id->bInterfaceNumber;
                    ESP_LOGD(TAG, "intf %u class=0x%02X subcl=0x%02X proto=0x%02X",
                             (unsigned)current_intf,
                             (unsigned)id->bInterfaceClass,
                             (unsigned)id->bInterfaceSubClass,
                             (unsigned)id->bInterfaceProtocol);
                }
                else if (btype == 0x05)   // ENDPOINT
                {
                    const usb_ep_desc_t* ed =
                        reinterpret_cast<const usb_ep_desc_t*>(p);
                    const uint8_t xfer_type = ed->bmAttributes & 0x03;
                    if (xfer_type == 0x03)   // Interrupt
                    {
                        const bool is_in = (ed->bEndpointAddress & 0x80) != 0;
                        if (is_in && ep_in == 0)
                        {
                            ep_in = ed->bEndpointAddress;
                            mps_in = ed->wMaxPacketSize;
                            found_intf = current_intf;
                        }
                        else if (!is_in && ep_out == 0)
                        {
                            ep_out = ed->bEndpointAddress;
                            mps_out = ed->wMaxPacketSize;
                            found_intf = current_intf;
                        }
                    }
                }
                p += blen;
            }

            if (found_intf < 0 || ep_in == 0 || ep_out == 0)
            {
                ESP_LOGW(TAG, "could not find IN+OUT interrupt endpoints");
                usb_host_device_close(s_client, dev);
                return false;
            }

            ESP_LOGI(TAG, "intf=%d ep_in=0x%02X (mps=%u) ep_out=0x%02X (mps=%u)",
                     found_intf,
                     (unsigned)ep_in, (unsigned)mps_in,
                     (unsigned)ep_out, (unsigned)mps_out);

            // Claim the interface.

            err = usb_host_interface_claim(s_client, dev,
                                           (uint8_t)found_intf, 0);
            if (err != ESP_OK)
            {
                ESP_LOGW(TAG, "interface_claim err=%d", (int)err);
                usb_host_device_close(s_client, dev);
                return false;
            }

            // Allocate the two reusable transfers. 128 bytes each.

            err = usb_host_transfer_alloc(HID_REPORT_SIZE, 0, &s_xfer_in);
            if (err != ESP_OK)
            {
                ESP_LOGE(TAG, "transfer_alloc IN err=%d", (int)err);
                usb_host_interface_release(s_client, dev, (uint8_t)found_intf);
                usb_host_device_close(s_client, dev);
                return false;
            }
            err = usb_host_transfer_alloc(HID_REPORT_SIZE, 0, &s_xfer_out);
            if (err != ESP_OK)
            {
                ESP_LOGE(TAG, "transfer_alloc OUT err=%d", (int)err);
                usb_host_transfer_free(s_xfer_in);
                s_xfer_in = nullptr;
                usb_host_interface_release(s_client, dev, (uint8_t)found_intf);
                usb_host_device_close(s_client, dev);
                return false;
            }

            // Pre-fill the transfer descriptors. The buffer pointer is
            // stable across submissions ; only num_bytes is set each
            // time (always 128 here, but we set it explicitly).

            s_xfer_in->device_handle = dev;
            s_xfer_in->bEndpointAddress = ep_in;
            s_xfer_in->callback = on_transfer_in;
            s_xfer_in->context = nullptr;
            s_xfer_in->timeout_ms = 0;     // we handle timeout via the semaphore

            s_xfer_out->device_handle = dev;
            s_xfer_out->bEndpointAddress = ep_out;
            s_xfer_out->callback = on_transfer_out;
            s_xfer_out->context = nullptr;
            s_xfer_out->timeout_ms = 0;

            // Commit state.

            s_dev_hdl = dev;
            s_dev_addr = addr;
            s_intf_num = (uint8_t)found_intf;
            s_ep_in_addr = ep_in;
            s_ep_out_addr = ep_out;
            s_ep_in_mps = mps_in;
            s_ep_out_mps = mps_out;
            s_connected = true;

            ESP_LOGI(TAG, "HSM token connected");
            return true;
        }

        // ---- Release / close ---------------------------------------------

        static void release_and_close_device()
        {
            s_connected = false;

            if (s_xfer_in != nullptr)
            {
                usb_host_endpoint_halt(s_dev_hdl, s_ep_in_addr);
                usb_host_endpoint_flush(s_dev_hdl, s_ep_in_addr);
                usb_host_transfer_free(s_xfer_in);
                s_xfer_in = nullptr;
            }
            if (s_xfer_out != nullptr)
            {
                usb_host_endpoint_halt(s_dev_hdl, s_ep_out_addr);
                usb_host_endpoint_flush(s_dev_hdl, s_ep_out_addr);
                usb_host_transfer_free(s_xfer_out);
                s_xfer_out = nullptr;
            }
            if (s_dev_hdl != nullptr)
            {
                usb_host_interface_release(s_client, s_dev_hdl, s_intf_num);
                usb_host_device_close(s_client, s_dev_hdl);
                s_dev_hdl = nullptr;
            }
            s_dev_addr = 0;
            s_intf_num = 0;
            s_ep_in_addr = 0;
            s_ep_out_addr = 0;
            s_ep_in_mps = 0;
            s_ep_out_mps = 0;
        }

        // ---- Transfer completion callbacks -------------------------------

        static void on_transfer_in(usb_transfer_t* t)
        {
            (void)t;
            BaseType_t hp_woken = pdFALSE;
            xSemaphoreGiveFromISR(s_sem_in, &hp_woken);
            if (hp_woken == pdTRUE)
            {
                portYIELD_FROM_ISR();
            }
        }

        static void on_transfer_out(usb_transfer_t* t)
        {
            (void)t;
            BaseType_t hp_woken = pdFALSE;
            xSemaphoreGiveFromISR(s_sem_out, &hp_woken);
            if (hp_woken == pdTRUE)
            {
                portYIELD_FROM_ISR();
            }
        }
    }

    // ---- Public API ------------------------------------------------------

    bool usbHostBegin()
    {
        // Idempotency : if we have already installed the stack, do
        // nothing. Useful if begin() is accidentally called twice.

        if (s_client != nullptr)
        {
            return true;
        }

        // Allocate sync primitives.

        s_sem_in = xSemaphoreCreateBinary();
        s_sem_out = xSemaphoreCreateBinary();
        s_exchange_mutex = xSemaphoreCreateMutex();
        if (s_sem_in == nullptr || s_sem_out == nullptr || s_exchange_mutex == nullptr)
        {
            ESP_LOGE(TAG, "failed to alloc sync primitives");
            return false;
        }

        // Install the USB host library. intr_flags = 0 means the
        // library picks an appropriate priority. The internal PHY is
        // auto-configured on ESP32-S3 ; we don't pass any phy config.

        usb_host_config_t host_cfg = {};
        host_cfg.skip_phy_setup = false;
        host_cfg.intr_flags = ESP_INTR_FLAG_LEVEL1;
        esp_err_t err = usb_host_install(&host_cfg);
        if (err != ESP_OK)
        {
            ESP_LOGE(TAG, "usb_host_install err=%d", (int)err);
            return false;
        }

        // Spawn the daemon task BEFORE registering the client. The
        // daemon must be running so the install can complete pending
        // bus enumeration work.

        BaseType_t ok = xTaskCreate(daemon_task, "usb_daemon",
                                    4096, nullptr, 6, &s_daemon_task);
        if (ok != pdPASS)
        {
            ESP_LOGE(TAG, "daemon task create failed");
            usb_host_uninstall();
            return false;
        }

        // Register a client. The event callback runs on the client task
        // (the one we spawn next), not on the daemon.

        usb_host_client_config_t client_cfg = {};
        client_cfg.is_synchronous = false;
        client_cfg.max_num_event_msg = 5;
        client_cfg.async.client_event_callback = client_event_cb;
        client_cfg.async.callback_arg = nullptr;
        err = usb_host_client_register(&client_cfg, &s_client);
        if (err != ESP_OK)
        {
            ESP_LOGE(TAG, "client_register err=%d", (int)err);
            return false;
        }

        ok = xTaskCreate(client_task, "usb_client",
                         4096, nullptr, 5, &s_client_task);
        if (ok != pdPASS)
        {
            ESP_LOGE(TAG, "client task create failed");
            usb_host_client_deregister(s_client);
            s_client = nullptr;
            return false;
        }

        ESP_LOGI(TAG, "USB host stack up");
        return true;
    }

    bool usbHostIsConnected()
    {
        return s_connected;
    }

    UsbResult usbHostExchange
    (
        const uint8_t* req,
        uint8_t* resp,
        uint32_t timeout_ms
    )
    {
        if (req == nullptr || resp == nullptr)
        {
            return UsbResult::InternalError;
        }

        // Serialise concurrent calls. We use a short wait to fail fast
        // if the caller does something silly.

        if (xSemaphoreTake(s_exchange_mutex, pdMS_TO_TICKS(50)) != pdTRUE)
        {
            return UsbResult::Busy;
        }

        if (!s_connected)
        {
            xSemaphoreGive(s_exchange_mutex);
            return UsbResult::NotConnected;
        }

        // Drain any leftover signals on the semaphores from a previous
        // aborted transfer. This is cheap and guards against ghosts.

        xSemaphoreTake(s_sem_out, 0);
        xSemaphoreTake(s_sem_in, 0);

        // --- OUT phase : send the request ----

        std::memcpy(s_xfer_out->data_buffer, req, HID_REPORT_SIZE);
        s_xfer_out->num_bytes = HID_REPORT_SIZE;
        esp_err_t err = usb_host_transfer_submit(s_xfer_out);
        if (err != ESP_OK)
        {
            ESP_LOGW(TAG, "submit OUT err=%d", (int)err);
            xSemaphoreGive(s_exchange_mutex);
            return UsbResult::TransferError;
        }

        // Wait for OUT completion. We give it the full timeout budget,
        // but in practice it's a few ms.

        if (xSemaphoreTake(s_sem_out, pdMS_TO_TICKS(timeout_ms)) != pdTRUE)
        {
            ESP_LOGW(TAG, "OUT timeout");
            // Best-effort cleanup. The transfer may still complete
            // later and signal the semaphore ; we'll drain it next call.
            usb_host_endpoint_halt(s_dev_hdl, s_ep_out_addr);
            usb_host_endpoint_flush(s_dev_hdl, s_ep_out_addr);
            usb_host_endpoint_clear(s_dev_hdl, s_ep_out_addr);
            xSemaphoreGive(s_exchange_mutex);
            return UsbResult::Timeout;
        }

        if (s_xfer_out->status != USB_TRANSFER_STATUS_COMPLETED)
        {
            ESP_LOGW(TAG, "OUT status=%d", (int)s_xfer_out->status);
            const UsbResult r = (s_xfer_out->status == USB_TRANSFER_STATUS_STALL)
                ? UsbResult::StallError
                : UsbResult::TransferError;
            xSemaphoreGive(s_exchange_mutex);
            return r;
        }

        // --- IN phase : poll until we get the reply or timeout --------
        //
        // The token may need to wait (touch-to-sign), so the IN can
        // take much longer than the OUT. We submit, wait on the
        // semaphore for the full timeout, and only retry/abort on
        // semaphore timeout.

        s_xfer_in->num_bytes = HID_REPORT_SIZE;
        err = usb_host_transfer_submit(s_xfer_in);
        if (err != ESP_OK)
        {
            ESP_LOGW(TAG, "submit IN err=%d", (int)err);
            xSemaphoreGive(s_exchange_mutex);
            return UsbResult::TransferError;
        }

        if (xSemaphoreTake(s_sem_in, pdMS_TO_TICKS(timeout_ms)) != pdTRUE)
        {
            ESP_LOGW(TAG, "IN timeout");
            usb_host_endpoint_halt(s_dev_hdl, s_ep_in_addr);
            usb_host_endpoint_flush(s_dev_hdl, s_ep_in_addr);
            usb_host_endpoint_clear(s_dev_hdl, s_ep_in_addr);
            xSemaphoreGive(s_exchange_mutex);
            return UsbResult::Timeout;
        }

        if (s_xfer_in->status != USB_TRANSFER_STATUS_COMPLETED)
        {
            ESP_LOGW(TAG, "IN status=%d", (int)s_xfer_in->status);
            const UsbResult r = (s_xfer_in->status == USB_TRANSFER_STATUS_STALL)
                ? UsbResult::StallError
                : UsbResult::TransferError;
            xSemaphoreGive(s_exchange_mutex);
            return r;
        }

        if (s_xfer_in->actual_num_bytes != HID_REPORT_SIZE)
        {
            ESP_LOGW(TAG, "IN short read: %d bytes",
                     (int)s_xfer_in->actual_num_bytes);
            xSemaphoreGive(s_exchange_mutex);
            return UsbResult::TransferError;
        }

        std::memcpy(resp, s_xfer_in->data_buffer, HID_REPORT_SIZE);
        xSemaphoreGive(s_exchange_mutex);
        return UsbResult::Ok;
    }

    const char* usbResultName(UsbResult r)
    {
        switch (r)
        {
            case UsbResult::Ok:            return "Ok";
            case UsbResult::NotConnected:  return "NotConnected";
            case UsbResult::Timeout:       return "Timeout";
            case UsbResult::TransferError: return "TransferError";
            case UsbResult::StallError:    return "StallError";
            case UsbResult::WrongDevice:   return "WrongDevice";
            case UsbResult::Busy:          return "Busy";
            case UsbResult::InternalError: return "InternalError";
        }
        return "Unknown";
    }
}
