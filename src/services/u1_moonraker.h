#pragma once

#include <Arduino.h>
#include <stdint.h>

#include "services/ams_slots.h"

// Snapmaker U1 over Moonraker, with paxx12 Extended Firmware and SpoolLink.
void u1LoadSettings();
bool u1Enabled();
bool u1Configured();
const char* u1Host();
uint16_t u1Port();
bool u1SetSettings(bool enabled, const char* host, uint16_t port);

int u1GetState(AmsSlotState& out, uint32_t timeout_ms);
int u1AssignSpool(int spool_id, uint8_t channel, uint32_t timeout_ms, uint32_t& confirmation);

// Browser requests are parked by their handlers and drained by appLoop().
void u1RequestWebRefresh();
bool u1QueueWebAssignment(int spool_id, uint8_t channel, uint32_t confirmation);
String u1WebStateJson();
void u1Tick();
bool u1AmsActive();
int u1AmsListPrinters(AmsPrinterList& out, uint32_t timeout_ms);
int u1AmsGetState(int printer_id, AmsSlotState& out, uint32_t timeout_ms);
int u1AmsAssign(int spool_id, int printer_id, int ams_id, int tray_id,
                uint32_t timeout_ms);

