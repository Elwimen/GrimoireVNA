/* Modified for GrimoireVNA: moved from DipStick vna_modules/dt_usbdrive.c (DT-2.0 test 7 + overlay-poc ae8c9b8); include paths flattened. See CREDITS.md. */
/*
 * USB drive mode, the USB side (make TARGET=F303 USBDRIVE=1). Included by usbcfg.c.
 * While it runs, the H4 is a USB drive (ST's mass storage ID 0483:5720) instead of the serial
 * port, so the PC and the firmware never use the card at the same time. It runs in the caller's
 * thread (the UI's): sweeps and the screen wait until DONE. The protocol is dt_msc.c.
 * GPL v3 or later, same as NanoVNA-D.
 */
#include "ff.h"
#include "diskio.h"
#include "dt_msc.c"

#define MSC_EP 1

static const uint8_t msc_device_descriptor_data[18] = {
  USB_DESC_DEVICE       (0x0110,           /* bcdUSB (1.1).                    */
                         0x00,             /* bDeviceClass: in the interface.  */
                         0x00, 0x00,
                         0x40,             /* bMaxPacketSize.                  */
                         0x0483,           /* idVendor (ST).                   */
                         0x5720,           /* idProduct (ST mass storage).     */
                         0x0200,
                         STR_MANUFACTURER, STR_PRODUCT, STR_SERIAL,
                         1)
};
static const USBDescriptor msc_device_descriptor = { sizeof msc_device_descriptor_data, msc_device_descriptor_data };

static const uint8_t msc_configuration_descriptor_data[32] = {
  USB_DESC_CONFIGURATION(32, 0x01, 0x01, 0, 0xC0, 500 / 2),
  USB_DESC_INTERFACE    (0x00, 0x00, 0x02,
                         0x08,             /* bInterfaceClass: mass storage.   */
                         0x06,             /* SCSI transparent command set.    */
                         0x50,             /* Bulk-Only Transport.             */
                         0),
  USB_DESC_ENDPOINT     (MSC_EP | 0x80, 0x02, 0x0040, 0x00),
  USB_DESC_ENDPOINT     (MSC_EP,        0x02, 0x0040, 0x00),
};
static const USBDescriptor msc_configuration_descriptor = { sizeof msc_configuration_descriptor_data, msc_configuration_descriptor_data };

static const USBDescriptor *msc_get_descriptor(USBDriver *usbp, uint8_t dtype, uint8_t dindex, uint16_t lang) {
  if (dtype == USB_DESCRIPTOR_DEVICE) return &msc_device_descriptor;
  if (dtype == USB_DESCRIPTOR_CONFIGURATION) return &msc_configuration_descriptor;
  return get_descriptor(usbp, dtype, dindex, lang);   // the serial port's strings
}

// The UI thread waits on msc_tr for each transfer; the USB interrupt wakes it
static thread_reference_t msc_tr;
static volatile uint8_t msc_done;
static volatile msg_t msc_msg;
static bool (*msc_stop)(void);                   // DONE pressed (polled while waiting)
static bool msc_quit;                            // it was: stays set (stop() takes the press)
static bool msc_should_stop(void) {
  if (!msc_quit && msc_stop && msc_stop()) msc_quit = true;
  return msc_quit;
}

static void msc_kickI(msg_t msg) { msc_done = 1; msc_msg = msg; osalThreadResumeI(&msc_tr, msg); }
static void msc_ep_cb(USBDriver *usbp, usbep_t ep) {
  (void)usbp; (void)ep;
  osalSysLockFromISR(); msc_kickI(MSG_OK); osalSysUnlockFromISR();
}

static USBInEndpointState msc_in_state;
static USBOutEndpointState msc_out_state;
static const USBEndpointConfig msc_ep_config = {
  USB_EP_MODE_TYPE_BULK, NULL, msc_ep_cb, msc_ep_cb, 0x0040, 0x0040, &msc_in_state, &msc_out_state
};

static void msc_usb_event(USBDriver *usbp, usbevent_t event) {
  chSysLockFromISR();
  switch (event) {
  case USB_EVENT_CONFIGURED: usbInitEndpointI(usbp, MSC_EP, &msc_ep_config); msc_kickI(MSG_RESET); break;
  case USB_EVENT_RESET:
  case USB_EVENT_SUSPEND:    msc_kickI(MSG_RESET); break;
  default: break;
  }
  chSysUnlockFromISR();
}

// Mass storage class requests: Get Max LUN (one LUN) and Bulk-Only Mass Storage Reset
static bool msc_requests_hook(USBDriver *usbp) {
  static uint8_t max_lun = 0;
  if ((usbp->setup.bmRequestType & (USB_RTYPE_TYPE_MASK | USB_RTYPE_RECIPIENT_MASK)) != (USB_RTYPE_TYPE_CLASS | USB_RTYPE_RECIPIENT_INTERFACE))
    return false;
  if (usbp->setup.bRequest == 0xFE) { usbSetupTransfer(usbp, &max_lun, 1, NULL); return true; }
  if (usbp->setup.bRequest == 0xFF) {
    osalSysLockFromISR(); msc_kickI(MSG_RESET); osalSysUnlockFromISR();
    usbSetupTransfer(usbp, NULL, 0, NULL);
    return true;
  }
  return false;
}

static const USBConfig msc_usbcfg = { msc_usb_event, msc_get_descriptor, msc_requests_hook, NULL };

// Wait for the transfer started under the lock: 0 done, -1 bus reset, -2 DONE pressed
static int msc_wait(void) {
  osalSysLock();
  while (!msc_done) {
    if (osalThreadSuspendTimeoutS(&msc_tr, MS2ST(50)) == MSG_TIMEOUT) {
      osalSysUnlock();
      if (msc_should_stop()) return -2;
      osalSysLock();
    }
  }
  msg_t m = msc_msg;
  msc_done = 0;
  osalSysUnlock();
  return m == MSG_OK ? 0 : -1;
}
static int msc_rx(void *ctx, uint8_t *buf, uint32_t n) {
  (void)ctx;
  osalSysLock();
  msc_done = 0;
  if (usbGetDriverStateI(&USBD1) != USB_ACTIVE) { osalSysUnlock(); return -1; }
  usbStartReceiveI(&USBD1, MSC_EP, buf, n);
  osalSysUnlock();
  int r = msc_wait();
  return r ? r : (int)usbGetReceiveTransactionSizeX(&USBD1, MSC_EP);
}
static int msc_tx(void *ctx, const uint8_t *buf, uint32_t n) {
  (void)ctx;
  osalSysLock();
  msc_done = 0;
  if (usbGetDriverStateI(&USBD1) != USB_ACTIVE) { osalSysUnlock(); return -1; }
  usbStartTransmitI(&USBD1, MSC_EP, buf, n);
  osalSysUnlock();
  int r = msc_wait();
  return r ? r : (int)n;
}
static int msc_read(void *ctx, uint32_t lba, uint8_t *buf) { (void)ctx; return disk_read(0, buf, lba, 1) != RES_OK; }
static int msc_write(void *ctx, uint32_t lba, const uint8_t *buf) { (void)ctx; return disk_write(0, buf, lba, 1) != RES_OK; }
static void msc_sync(void *ctx) { (void)ctx; disk_ioctl(0, CTRL_SYNC, NULL); }

volatile bool dt_usbdrive_on;                    // main.c: the shell leaves USB alone
static uint8_t msc_sector[DT_MSC_SECTOR];       // main RAM: the card's DMA reaches it

static void msc_switch(const USBConfig *cfg) {
  usbDisconnectBus(&USBD1);
  usbStop(&USBD1);
  chThdSleepMilliseconds(250);                   // long enough for the PC to see it go
  usbStart(&USBD1, cfg);
  usbConnectBus(&USBD1);
}

// Run until DONE: stop() is polled, status() redraws. Returns 0, or -1 with no card.
int dt_usbdrive_run(bool (*stop)(void), void (*status)(const dt_usbdrive_t *)) {
  dt_usbdrive_t st = {0};
  bool wp = false;
  if (disk_initialize(0) != 0 || (st.sectors = sd_card_sectors(&wp)) == 0) return -1;
  dt_msc_t m = { msc_rx, msc_tx, msc_read, msc_write, msc_sync, NULL, msc_sector, st.sectors, wp, 0, 0, 0, 0, 0 };
  msc_stop = stop; msc_quit = false;
  chSysLock(); sduDisconnectI(&SDU1); chSysUnlock();   // a PC program on the serial port sees it close
  dt_usbdrive_on = true;
  msc_switch(&msc_usbcfg);
  systime_t shown = 0;
  status(&st);
  for (;;) {
    if (msc_should_stop()) break;
    bool up = usbGetDriverStateI(&USBD1) == USB_ACTIVE;
    if (up != st.connected) { st.connected = up; status(&st); }
    if (!up) { chThdSleepMilliseconds(50); continue; }
    if (dt_msc_step(&m) == 1) { st.ejected = 1; status(&st); }   // < 0: reset, unplugged or DONE (checked above)
    st.kb_read = m.rd_sectors / 2; st.kb_written = m.wr_sectors / 2;
    if (chVTGetSystemTimeX() - shown > MS2ST(500)) { shown = chVTGetSystemTimeX(); status(&st); }   // the counts
  }
  disk_ioctl(0, CTRL_SYNC, NULL);
  msc_switch(&usbcfg);                           // the serial port again: usb_event() restarts SDU1
  dt_usbdrive_on = false;
  msc_stop = NULL;
  return 0;
}
