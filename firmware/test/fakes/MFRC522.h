// RC522 stand-in. The card on the reader is `fake::rfid`; tests place and lift it.
//
// `halts = true` (default) models the real chip: PICC_HaltA() puts the card to sleep and PICC_IsNewCardPresent()
// (a REQA) does not wake a halted card, so a card that stays on the reader is read exactly once. Lifting it out of the
// field resets it. `halts = false` is a reader that keeps answering, which exercises the firmware's own debounce.
#pragma once
#include "Arduino.h"

namespace fake {
struct Rfid {
    bool present = false;
    bool halted = false;
    bool halts = true;
    uint8_t version = 0x92;
    std::vector<uint8_t> uid;
    int inits = 0;
};
inline Rfid rfid;

inline void placeCard(std::vector<uint8_t> uid) { rfid.present = true; rfid.halted = false; rfid.uid = std::move(uid); }
inline void removeCard() { rfid.present = false; rfid.halted = false; }
}

class MFRC522 {
public:
    enum PCD_Register : uint8_t { VersionReg = 0x37 << 1 };

    struct Uid {
        uint8_t size = 0;
        uint8_t uidByte[10] = {};
        uint8_t sak = 0;
    } uid;

    MFRC522(uint8_t, uint8_t) {}

    void PCD_Init() { fake::rfid.inits++; }
    uint8_t PCD_ReadRegister(PCD_Register) { return fake::rfid.version; }

    bool PICC_IsNewCardPresent() { return fake::rfid.present && !fake::rfid.halted; }
    bool PICC_ReadCardSerial() {
        if (!fake::rfid.present) return false;
        uid.size = (uint8_t)fake::rfid.uid.size();
        for (size_t i = 0; i < fake::rfid.uid.size() && i < sizeof uid.uidByte; i++) uid.uidByte[i] = fake::rfid.uid[i];
        return true;
    }
    uint8_t PICC_HaltA() { if (fake::rfid.halts) fake::rfid.halted = true; return 0; }
    void PCD_StopCrypto1() {}
};
