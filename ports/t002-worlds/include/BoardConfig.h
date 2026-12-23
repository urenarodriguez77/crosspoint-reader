#pragma once

// Stands in for the FreeInk SDK's board file, which has no profile for the
// CrowPanel 5.79". These are the only settings the SDK's keyboard host reads,
// with the SDK's own defaults.
#ifndef FREEINK_CAP_BLE_HID_HOST
#error "Set FREEINK_CAP_BLE_HID_HOST in platformio.ini"
#endif
#ifndef FREEINK_BLE_HID_SHOW_UNNAMED_DEVICES
#define FREEINK_BLE_HID_SHOW_UNNAMED_DEVICES 0
#endif
#ifndef FREEINK_BLE_HID_REQUIRE_MITM
#define FREEINK_BLE_HID_REQUIRE_MITM 0
#endif
