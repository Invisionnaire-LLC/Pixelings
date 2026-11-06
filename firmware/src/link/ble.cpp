#ifndef NATIVE_BUILD

#include "ble.h"

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <Update.h>
#include <mbedtls/bignum.h>
#include <mbedtls/ecdsa.h>
#include <mbedtls/ecp.h>
#include <mbedtls/sha256.h>

#include "line_reader.h"
#include "ota.h"
#include "update_key.h"

namespace {

const char* const SERVICE_UUID = "617dcf00-e84e-408d-8078-672448e7d529";
const char* const RX_UUID = "b975b55e-d478-4ea2-81c1-11ad11109138";
const char* const TX_UUID = "9f11b275-c823-4e69-b2e0-ba5b48defea8";
const char* const UPDATE_UUID = "4b5ba5b4-26b7-42e6-b343-154363d9207a";
const char* const IMAGE_UUID = "ed2429fe-8892-406e-a8d6-e6c15622c81e";

// Writes arrive on the NimBLE host task; the loop drains them. A byte queue,
// not a line buffer, so a line split across writes comes out whole.
constexpr size_t QUEUE = 2048;
char queue[QUEUE];
volatile size_t head = 0, tail = 0;
portMUX_TYPE queueLock = portMUX_INITIALIZER_UNLOCKED;

NimBLEServer* server = nullptr;
NimBLECharacteristic* tx = nullptr;
volatile bool connected = false;
volatile uint16_t connHandle = 0;
// Hung up on the Mac ahead of a restart into new firmware.
bool leaving = false;
LineReader reader;
uint32_t lines = 0;

// A firmware update's progress (see below), the image's running SHA-256 and
// the signature it must match.
mbedtls_sha256_context otaHash;
uint8_t otaSignature[64];
uint32_t otaSize = 0, otaGot = 0;
volatile int otaPercent = -1;
// When to restart into the new firmware (0: not yet).
volatile uint32_t restartAt = 0;

class Rx : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c, NimBLEConnInfo&) override {
    const std::string v = c->getValue();
    portENTER_CRITICAL(&queueLock);
    for (const char ch : v) {
      const size_t next = (head + 1) % QUEUE;
      if (next == tail) break;  // full: the rest is lost, the next line resyncs
      queue[head] = ch;
      head = next;
    }
    portEXIT_CRITICAL(&queueLock);
  }
};

class LinkServer : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer* server, NimBLEConnInfo& info) override {
    connected = true;
    connHandle = info.getConnHandle();
    // A quicker rhythm (7.5-15 ms, 5 s timeout) than a Mac's default: a
    // firmware update is about a thousand times the size of a state line.
    server->updateConnParams(info.getConnHandle(), 6, 12, 0, 500);
  }
  void onDisconnect(NimBLEServer*, NimBLEConnInfo&, int) override {
    connected = false;
    // Gone mid-update: the running firmware stays.
    if (Update.isRunning() && restartAt == 0) {
      Update.abort();
      otaPercent = -1;
      Serial.println("ota: link lost, update abandoned");
    }
  }
};

void replyBle(const char* line) {
  if (tx == nullptr || !connected) return;
  tx->setValue((const uint8_t*)line, strlen(line));
  tx->notify();
}

// ---- Firmware update (link/ota.h) ----
// Written on the NimBLE host task: the Mac sends each piece with a response,
// so a piece is on flash before the next one comes.

void otaFail(const char* why) {
  if (Update.isRunning()) Update.abort();
  otaPercent = -1;
  char out[96];
  snprintf(out, sizeof out, "ota error %s", why);
  Serial.println(out);
  replyBle(out);
}

// Signed with the private half of UPDATE_PUBLIC_KEY (ECDSA P-256, r then s).
bool signedByOurKey(const uint8_t hash[32], const uint8_t signature[64]) {
  mbedtls_ecp_group group;
  mbedtls_ecp_point key;
  mbedtls_mpi r, s;
  mbedtls_ecp_group_init(&group);
  mbedtls_ecp_point_init(&key);
  mbedtls_mpi_init(&r);
  mbedtls_mpi_init(&s);
  const bool ok = mbedtls_ecp_group_load(&group, MBEDTLS_ECP_DP_SECP256R1) == 0 &&
                  mbedtls_ecp_point_read_binary(&group, &key, UPDATE_PUBLIC_KEY, sizeof UPDATE_PUBLIC_KEY) == 0 &&
                  mbedtls_mpi_read_binary(&r, signature, 32) == 0 &&
                  mbedtls_mpi_read_binary(&s, signature + 32, 32) == 0 &&
                  mbedtls_ecdsa_verify(&group, hash, 32, &key, &r, &s) == 0;
  mbedtls_mpi_free(&s);
  mbedtls_mpi_free(&r);
  mbedtls_ecp_point_free(&key);
  mbedtls_ecp_group_free(&group);
  return ok;
}

class UpdateControl : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c, NimBLEConnInfo&) override {
    const std::string v = c->getValue();
    UpdateBegin b;
    if (parseUpdateBegin(v.c_str(), &b)) {
      if (Update.isRunning()) Update.abort();
      if (!Update.begin(b.size) || !Update.setMD5(b.md5)) return otaFail(Update.errorString());
      memcpy(otaSignature, b.signature, sizeof otaSignature);
      mbedtls_sha256_init(&otaHash);
      mbedtls_sha256_starts(&otaHash, 0);
      otaSize = b.size;
      otaGot = 0;
      otaPercent = 0;
      Serial.printf("ota: receiving %u bytes\n", (unsigned)b.size);
      replyBle("ota ready");
    } else if (v.rfind("begin", 0) == 0) {
      otaFail("unsigned or malformed begin");
    } else if (v.rfind("end", 0) == 0) {
      if (!Update.isRunning()) return otaFail("nothing to end");
      if (otaGot != otaSize) return otaFail("short image");
      uint8_t hash[32];
      mbedtls_sha256_finish(&otaHash, hash);
      mbedtls_sha256_free(&otaHash);
      // Before anything switches: only firmware signed on the Mac runs here.
      if (!signedByOurKey(hash, otaSignature)) return otaFail("not signed with this Mac's key");
      if (!Update.end()) return otaFail(Update.errorString());
      otaPercent = 100;
      Serial.println("ota: ok, restarting");
      replyBle("ota ok");
      restartAt = millis() + 800;
    } else if (v.rfind("abort", 0) == 0) {
      if (Update.isRunning()) Update.abort();
      otaPercent = -1;
      replyBle("ota aborted");
    }
  }
};

class UpdateImage : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c, NimBLEConnInfo&) override {
    if (!Update.isRunning()) return;
    const std::string v = c->getValue();
    if (otaGot + v.size() > otaSize) return otaFail("too long");
    if (Update.write((uint8_t*)v.data(), v.size()) != v.size()) return otaFail(Update.errorString());
    mbedtls_sha256_update(&otaHash, (const uint8_t*)v.data(), v.size());
    otaGot += v.size();
    const int pct = (int)((uint64_t)otaGot * 100 / otaSize);
    if (pct != otaPercent) {
      otaPercent = pct;
      char out[16];
      snprintf(out, sizeof out, "ota %d", pct);
      replyBle(out);
    }
  }
};

}  // namespace

void ble_link_init() {
  char name[16];
  const uint64_t mac = ESP.getEfuseMac();
  snprintf(name, sizeof name, "Clawd-%02X%02X", (unsigned)((mac >> 32) & 0xFF), (unsigned)((mac >> 40) & 0xFF));
  NimBLEDevice::init(name);
  // No pairing here. Pairings left in flash by other firmware (Clawdmeter
  // paired this board as a keyboard) make a Mac try to resume an encrypted
  // link the board can no longer serve, and the connection stalls.
  if (NimBLEDevice::getNumBonds() > 0) {
    Serial.printf("ble: forgetting %d old pairing(s)\n", NimBLEDevice::getNumBonds());
    NimBLEDevice::deleteAllBonds();
  }

  server = NimBLEDevice::createServer();
  static LinkServer serverCallbacks;
  server->setCallbacks(&serverCallbacks);
  server->advertiseOnDisconnect(true);

  NimBLEService* service = server->createService(SERVICE_UUID);
  NimBLECharacteristic* rx = service->createCharacteristic(RX_UUID, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
  static Rx rxCallbacks;
  rx->setCallbacks(&rxCallbacks);
  tx = service->createCharacteristic(TX_UUID, NIMBLE_PROPERTY::NOTIFY);
  NimBLECharacteristic* update = service->createCharacteristic(UPDATE_UUID, NIMBLE_PROPERTY::WRITE);
  static UpdateControl updateCallbacks;
  update->setCallbacks(&updateCallbacks);
  NimBLECharacteristic* image = service->createCharacteristic(IMAGE_UUID, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
  static UpdateImage imageCallbacks;
  image->setCallbacks(&imageCallbacks);
  service->start();

  // The 128-bit service UUID fills most of the advertisement; the name goes
  // in the scan response.
  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  adv->addServiceUUID(SERVICE_UUID);
  NimBLEAdvertisementData scan;
  scan.setName(name);
  adv->setScanResponseData(scan);
  adv->enableScanResponse(true);
  const bool ok = adv->start();
  Serial.printf("ble: advertising as %s (%s), heap free %u\n", name, ok ? "ok" : "failed", (unsigned)ESP.getFreeHeap());
}

void ble_link_poll(Desk& link, uint32_t now, const InfoExtra& extra) {
  if (restartAt != 0) {
    // Hang up cleanly before restarting, and stop advertising so the Mac
    // cannot reconnect to the old firmware in between: a link that just
    // vanishes leaves macOS holding it for most of a minute.
    const int32_t left = (int32_t)(restartAt - now);
    if (!leaving && left <= 400) {
      leaving = true;
      server->advertiseOnDisconnect(false);
      NimBLEDevice::stopAdvertising();
      if (connected) server->disconnect(connHandle);
    }
    if (left <= 0) ESP.restart();
  }
  for (int budget = 0; budget < (int)QUEUE; budget++) {
    char c;
    portENTER_CRITICAL(&queueLock);
    const bool any = tail != head;
    if (any) {
      c = queue[tail];
      tail = (tail + 1) % QUEUE;
    }
    portEXIT_CRITICAL(&queueLock);
    if (!any) break;
    if (reader.push(c)) {
      if (reader.line()[0] == '{') lines++;
      linkHandleLine(link, reader.line(), now, extra, replyBle);
    }
  }
}

bool ble_link_connected() { return connected; }

uint32_t ble_link_lines() { return lines; }

int ble_link_updating() { return otaPercent; }

void ble_link_restart() { restartAt = millis() + 800; }

void ble_link_send(const char* line) { replyBle(line); }

#endif
