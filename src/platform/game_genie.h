#pragma once
#include <cctype>
#include <cstdint>
#include <optional>
#include <string_view>

// Decoded NES Game Genie code.
struct GGCode {
    uint16_t address; // CPU address ($8000–$FFFF)
    uint8_t  value;   // replacement byte
    int      compare; // -1 = unconditional (6-char); 0–255 = conditional (8-char)
};

// Decode a 6- or 8-character NES Game Genie code.
// Returns nullopt if the code is invalid (wrong length or illegal characters).
//
// Bit layout (alphabet APZLGITYEOXUKSVN, each letter = 4-bit nibble n[i]):
//   6-char  ABCDEF  encodes value[7:0] + address[14:0] (bit15 implicit 1)
//   8-char  ABCDEFGH  adds compare[7:0] encoded in F[0] + G[3:0] + H[3:1]
inline std::optional<GGCode> decode_game_genie(std::string_view code) {
    static constexpr char ALPHABET[] = "APZLGITYEOXUKSVN";
    const int len = (int)code.size();
    if (len != 6 && len != 8) return std::nullopt;

    uint8_t n[8] = {};
    for (int i = 0; i < len; i++) {
        char ch = (char)std::toupper((unsigned char)code[i]);
        int pos = -1;
        for (int j = 0; j < 16; j++) {
            if (ALPHABET[j] == ch) { pos = j; break; }
        }
        if (pos < 0) return std::nullopt;
        n[i] = (uint8_t)pos;
    }

    // value bits: v7=n[3][3], v6=n[5][2], v5=n[5][1], v4..v1=n[0][3:0], v0=n[1][3]
    uint8_t value = (uint8_t)(
          ((n[3] & 0x8) << 4)   // v7 → bit7
        | ((n[5] & 0x6) << 4)   // v6,v5 → bits 6,5
        | ((n[0] & 0xF) << 1)   // v4..v1 → bits 4..1
        | ((n[1] & 0x8) >> 3)   // v0 → bit0
    );

    // address bits: a14..a12=n[1][2:0], a11..a8=n[2][3:0],
    //               a7..a5=n[3][2:0], a4..a1=n[4][3:0], a0=n[5][3]
    uint16_t address = (uint16_t)(
          0x8000u
        | ((uint16_t)(n[1] & 0x7) << 12)  // a14..a12
        | ((uint16_t)(n[2] & 0xF) << 8)   // a11..a8
        | ((uint16_t)(n[3] & 0x7) << 5)   // a7..a5
        | ((uint16_t)(n[4] & 0xF) << 1)   // a4..a1
        | ((n[5] & 0x8) >> 3)              // a0
    );

    int compare = -1;
    if (len == 8) {
        // compare bits: k7=n[5][0], k6..k3=n[6][3:0], k2..k0=n[7][3:1]
        compare = (int)(uint8_t)(
              ((n[5] & 0x1) << 7)   // k7
            | ((n[6] & 0xF) << 3)   // k6..k3
            | ((n[7] & 0xE) >> 1)   // k2..k0
        );
    }

    return GGCode{address, value, compare};
}
