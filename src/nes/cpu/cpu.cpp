#include "cpu.h"
#include "nes/bus.h"
#include <stdexcept>

// ── Length-counter lookup table (shared with APU) ──────────────────────
static const uint8_t LENGTH_TABLE[32] = {
    10,254, 20,  2, 40,  4, 80,  6, 160,  8, 60, 10, 14, 12, 26, 14,
    12, 16, 24, 18, 48, 20, 96, 22, 192, 24, 72, 26, 16, 28, 32, 30
};

CPU::CPU(Bus& bus) : bus_(bus) {}

// ── Reset ────────────────────────────────────────────────────────────────

void CPU::reset() {
    a  = 0;
    x  = 0;
    y  = 0;
    sp = 0xFD;
    set_p(0x24); // IRQ disable set, unused set

    pc = read_word(0xFFFC);
    total_cycles = 7; // reset takes 7 cycles
}

// ── Interrupts ────────────────────────────────────────────────────────────

void CPU::irq() {
    if (!p.i) {
        irq_pending_ = true;
    }
}

void CPU::nmi() {
    nmi_pending_ = true;
}

void CPU::service_interrupt(uint16_t vector, bool is_brk) {
    push16(pc);
    uint8_t flags = get_p();
    if (is_brk) flags |=  0x10; // B flag set for BRK
    else        flags &= ~0x10; // B flag clear for IRQ/NMI
    flags |= 0x20; // U always set when pushed
    push(flags);
    p.i = 1;
    pc = read_word(vector);
}

// ── Memory helpers ────────────────────────────────────────────────────────

uint8_t CPU::read(uint16_t addr) {
    return bus_.cpu_read(addr);
}

void CPU::write(uint16_t addr, uint8_t data) {
    bus_.cpu_write(addr, data);
}

uint8_t CPU::fetch_byte() {
    return read(pc++);
}

uint16_t CPU::fetch_word() {
    uint8_t lo = read(pc++);
    uint8_t hi = read(pc++);
    return (uint16_t)((hi << 8) | lo);
}

uint16_t CPU::read_word(uint16_t addr) {
    uint8_t lo = read(addr);
    // 6502 indirect JMP bug: if low byte is at $xxFF, high byte wraps to $xx00
    uint8_t hi = read((addr & 0xFF00) | ((addr + 1) & 0x00FF));
    return (uint16_t)((hi << 8) | lo);
}

// ── Stack helpers ─────────────────────────────────────────────────────────

void CPU::push(uint8_t val) {
    write(0x0100 + sp, val);
    sp--;
}

uint8_t CPU::pop() {
    sp++;
    return read(0x0100 + sp);
}

void CPU::push16(uint16_t val) {
    push((val >> 8) & 0xFF);
    push(val & 0xFF);
}

uint16_t CPU::pop16() {
    uint8_t lo = pop();
    uint8_t hi = pop();
    return (uint16_t)((hi << 8) | lo);
}

// ── Flag helpers ──────────────────────────────────────────────────────────

uint8_t CPU::get_p() const {
    return (p.n << 7) | (p.v << 6) | (p.u << 5) | (p.b << 4) |
           (p.d << 3) | (p.i << 2) | (p.z << 1) | (p.c << 0);
}

void CPU::set_p(uint8_t val) {
    p.n = (val >> 7) & 1;
    p.v = (val >> 6) & 1;
    p.u = (val >> 5) & 1;
    p.b = (val >> 4) & 1;
    p.d = (val >> 3) & 1;
    p.i = (val >> 2) & 1;
    p.z = (val >> 1) & 1;
    p.c = (val >> 0) & 1;
}

void CPU::set_nz(uint8_t val) {
    p.z = (val == 0) ? 1 : 0;
    p.n = (val & 0x80) ? 1 : 0;
}

// ── Addressing modes ──────────────────────────────────────────────────────

uint16_t CPU::addr_imm()  { return pc++; }
uint16_t CPU::addr_zp()   { return fetch_byte(); }
uint16_t CPU::addr_zpx()  { return (fetch_byte() + x) & 0xFF; }
uint16_t CPU::addr_zpy()  { return (fetch_byte() + y) & 0xFF; }
uint16_t CPU::addr_abs()  { return fetch_word(); }

uint16_t CPU::addr_abx(bool& page_cross) {
    uint16_t base = fetch_word();
    uint16_t eff  = base + x;
    page_cross = ((base & 0xFF00) != (eff & 0xFF00));
    return eff;
}

uint16_t CPU::addr_aby(bool& page_cross) {
    uint16_t base = fetch_word();
    uint16_t eff  = base + y;
    page_cross = ((base & 0xFF00) != (eff & 0xFF00));
    return eff;
}

uint16_t CPU::addr_ind() {
    uint16_t ptr = fetch_word();
    return read_word(ptr); // uses the 6502 page-wrap bug
}

uint16_t CPU::addr_izx() {
    uint8_t  zp   = (fetch_byte() + x) & 0xFF;
    uint8_t  lo   = read(zp);
    uint8_t  hi   = read((zp + 1) & 0xFF);
    return (uint16_t)((hi << 8) | lo);
}

uint16_t CPU::addr_izy(bool& page_cross) {
    uint8_t  zp   = fetch_byte();
    uint8_t  lo   = read(zp);
    uint8_t  hi   = read((zp + 1) & 0xFF);
    uint16_t base = (uint16_t)((hi << 8) | lo);
    uint16_t eff  = base + y;
    page_cross = ((base & 0xFF00) != (eff & 0xFF00));
    return eff;
}

// ── Main step ─────────────────────────────────────────────────────────────
//
// Dispatch table entry: {base_cycles, handler lambda}
// Unofficial opcodes that appear in popular games are also implemented.

uint32_t CPU::step() {
    // Service NMI first (higher priority)
    if (nmi_pending_) {
        nmi_pending_ = false;
        service_interrupt(0xFFFA, false);
        total_cycles += 7;
        return 7;
    }
    // IRQ (only when I flag is clear)
    if (irq_pending_) {
        irq_pending_ = false;
        service_interrupt(0xFFFE, false);
        total_cycles += 7;
        return 7;
    }

    uint8_t op    = fetch_byte();
    uint32_t cyc  = 0;
    bool page_cross = false;
    uint16_t addr = 0;

    switch (op) {
        // ── ADC ──────────────────────────────────────────────────────────
        case 0x69: addr = addr_imm();       op_adc(addr); cyc = 2; break;
        case 0x65: addr = addr_zp();        op_adc(addr); cyc = 3; break;
        case 0x75: addr = addr_zpx();       op_adc(addr); cyc = 4; break;
        case 0x6D: addr = addr_abs();       op_adc(addr); cyc = 4; break;
        case 0x7D: addr = addr_abx(page_cross); op_adc(addr); cyc = 4 + page_cross; break;
        case 0x79: addr = addr_aby(page_cross); op_adc(addr); cyc = 4 + page_cross; break;
        case 0x61: addr = addr_izx();       op_adc(addr); cyc = 6; break;
        case 0x71: addr = addr_izy(page_cross); op_adc(addr); cyc = 5 + page_cross; break;

        // ── AND ──────────────────────────────────────────────────────────
        case 0x29: addr = addr_imm();       op_and(addr); cyc = 2; break;
        case 0x25: addr = addr_zp();        op_and(addr); cyc = 3; break;
        case 0x35: addr = addr_zpx();       op_and(addr); cyc = 4; break;
        case 0x2D: addr = addr_abs();       op_and(addr); cyc = 4; break;
        case 0x3D: addr = addr_abx(page_cross); op_and(addr); cyc = 4 + page_cross; break;
        case 0x39: addr = addr_aby(page_cross); op_and(addr); cyc = 4 + page_cross; break;
        case 0x21: addr = addr_izx();       op_and(addr); cyc = 6; break;
        case 0x31: addr = addr_izy(page_cross); op_and(addr); cyc = 5 + page_cross; break;

        // ── ASL ──────────────────────────────────────────────────────────
        case 0x0A: a = op_asl(a);           set_nz(a); cyc = 2; break;
        case 0x06: addr = addr_zp();        op_asl_m(addr); cyc = 5; break;
        case 0x16: addr = addr_zpx();       op_asl_m(addr); cyc = 6; break;
        case 0x0E: addr = addr_abs();       op_asl_m(addr); cyc = 6; break;
        case 0x1E: addr = addr_abx(page_cross); op_asl_m(addr); cyc = 7; break;

        // ── BCC / BCS / BEQ / BMI / BNE / BPL / BVC / BVS ──────────────
        case 0x90: cyc = 2 + op_bcc(); break;
        case 0xB0: cyc = 2 + op_bcs(); break;
        case 0xF0: cyc = 2 + op_beq(); break;
        case 0x30: cyc = 2 + op_bmi(); break;
        case 0xD0: cyc = 2 + op_bne(); break;
        case 0x10: cyc = 2 + op_bpl(); break;
        case 0x50: cyc = 2 + op_bvc(); break;
        case 0x70: cyc = 2 + op_bvs(); break;

        // ── BIT ──────────────────────────────────────────────────────────
        case 0x24: addr = addr_zp();  op_bit(addr); cyc = 3; break;
        case 0x2C: addr = addr_abs(); op_bit(addr); cyc = 4; break;

        // ── BRK ──────────────────────────────────────────────────────────
        case 0x00: op_brk(); cyc = 7; break;

        // ── CLC / CLD / CLI / CLV ─────────────────────────────────────────
        case 0x18: op_clc(); cyc = 2; break;
        case 0xD8: op_cld(); cyc = 2; break;
        case 0x58: op_cli(); cyc = 2; break;
        case 0xB8: op_clv(); cyc = 2; break;

        // ── CMP ──────────────────────────────────────────────────────────
        case 0xC9: addr = addr_imm();       op_cmp(addr); cyc = 2; break;
        case 0xC5: addr = addr_zp();        op_cmp(addr); cyc = 3; break;
        case 0xD5: addr = addr_zpx();       op_cmp(addr); cyc = 4; break;
        case 0xCD: addr = addr_abs();       op_cmp(addr); cyc = 4; break;
        case 0xDD: addr = addr_abx(page_cross); op_cmp(addr); cyc = 4 + page_cross; break;
        case 0xD9: addr = addr_aby(page_cross); op_cmp(addr); cyc = 4 + page_cross; break;
        case 0xC1: addr = addr_izx();       op_cmp(addr); cyc = 6; break;
        case 0xD1: addr = addr_izy(page_cross); op_cmp(addr); cyc = 5 + page_cross; break;

        // ── CPX ──────────────────────────────────────────────────────────
        case 0xE0: addr = addr_imm(); op_cpx(addr); cyc = 2; break;
        case 0xE4: addr = addr_zp();  op_cpx(addr); cyc = 3; break;
        case 0xEC: addr = addr_abs(); op_cpx(addr); cyc = 4; break;

        // ── CPY ──────────────────────────────────────────────────────────
        case 0xC0: addr = addr_imm(); op_cpy(addr); cyc = 2; break;
        case 0xC4: addr = addr_zp();  op_cpy(addr); cyc = 3; break;
        case 0xCC: addr = addr_abs(); op_cpy(addr); cyc = 4; break;

        // ── DEC ──────────────────────────────────────────────────────────
        case 0xC6: addr = addr_zp();  op_dec(addr); cyc = 5; break;
        case 0xD6: addr = addr_zpx(); op_dec(addr); cyc = 6; break;
        case 0xCE: addr = addr_abs(); op_dec(addr); cyc = 6; break;
        case 0xDE: addr = addr_abx(page_cross); op_dec(addr); cyc = 7; break;

        // ── DEX / DEY ────────────────────────────────────────────────────
        case 0xCA: op_dex(); cyc = 2; break;
        case 0x88: op_dey(); cyc = 2; break;

        // ── EOR ──────────────────────────────────────────────────────────
        case 0x49: addr = addr_imm();       op_eor(addr); cyc = 2; break;
        case 0x45: addr = addr_zp();        op_eor(addr); cyc = 3; break;
        case 0x55: addr = addr_zpx();       op_eor(addr); cyc = 4; break;
        case 0x4D: addr = addr_abs();       op_eor(addr); cyc = 4; break;
        case 0x5D: addr = addr_abx(page_cross); op_eor(addr); cyc = 4 + page_cross; break;
        case 0x59: addr = addr_aby(page_cross); op_eor(addr); cyc = 4 + page_cross; break;
        case 0x41: addr = addr_izx();       op_eor(addr); cyc = 6; break;
        case 0x51: addr = addr_izy(page_cross); op_eor(addr); cyc = 5 + page_cross; break;

        // ── INC ──────────────────────────────────────────────────────────
        case 0xE6: addr = addr_zp();  op_inc(addr); cyc = 5; break;
        case 0xF6: addr = addr_zpx(); op_inc(addr); cyc = 6; break;
        case 0xEE: addr = addr_abs(); op_inc(addr); cyc = 6; break;
        case 0xFE: addr = addr_abx(page_cross); op_inc(addr); cyc = 7; break;

        // ── INX / INY ────────────────────────────────────────────────────
        case 0xE8: op_inx(); cyc = 2; break;
        case 0xC8: op_iny(); cyc = 2; break;

        // ── JMP ──────────────────────────────────────────────────────────
        case 0x4C: addr = addr_abs(); op_jmp(addr); cyc = 3; break;
        case 0x6C: addr = addr_ind(); op_jmp(addr); cyc = 5; break;

        // ── JSR ──────────────────────────────────────────────────────────
        case 0x20: addr = addr_abs(); op_jsr(addr); cyc = 6; break;

        // ── LDA ──────────────────────────────────────────────────────────
        case 0xA9: addr = addr_imm();       op_lda(addr); cyc = 2; break;
        case 0xA5: addr = addr_zp();        op_lda(addr); cyc = 3; break;
        case 0xB5: addr = addr_zpx();       op_lda(addr); cyc = 4; break;
        case 0xAD: addr = addr_abs();       op_lda(addr); cyc = 4; break;
        case 0xBD: addr = addr_abx(page_cross); op_lda(addr); cyc = 4 + page_cross; break;
        case 0xB9: addr = addr_aby(page_cross); op_lda(addr); cyc = 4 + page_cross; break;
        case 0xA1: addr = addr_izx();       op_lda(addr); cyc = 6; break;
        case 0xB1: addr = addr_izy(page_cross); op_lda(addr); cyc = 5 + page_cross; break;

        // ── LDX ──────────────────────────────────────────────────────────
        case 0xA2: addr = addr_imm();       op_ldx(addr); cyc = 2; break;
        case 0xA6: addr = addr_zp();        op_ldx(addr); cyc = 3; break;
        case 0xB6: addr = addr_zpy();       op_ldx(addr); cyc = 4; break;
        case 0xAE: addr = addr_abs();       op_ldx(addr); cyc = 4; break;
        case 0xBE: addr = addr_aby(page_cross); op_ldx(addr); cyc = 4 + page_cross; break;

        // ── LDY ──────────────────────────────────────────────────────────
        case 0xA0: addr = addr_imm();       op_ldy(addr); cyc = 2; break;
        case 0xA4: addr = addr_zp();        op_ldy(addr); cyc = 3; break;
        case 0xB4: addr = addr_zpx();       op_ldy(addr); cyc = 4; break;
        case 0xAC: addr = addr_abs();       op_ldy(addr); cyc = 4; break;
        case 0xBC: addr = addr_abx(page_cross); op_ldy(addr); cyc = 4 + page_cross; break;

        // ── LSR ──────────────────────────────────────────────────────────
        case 0x4A: a = op_lsr(a); cyc = 2; break;
        case 0x46: addr = addr_zp();  op_lsr_m(addr); cyc = 5; break;
        case 0x56: addr = addr_zpx(); op_lsr_m(addr); cyc = 6; break;
        case 0x4E: addr = addr_abs(); op_lsr_m(addr); cyc = 6; break;
        case 0x5E: addr = addr_abx(page_cross); op_lsr_m(addr); cyc = 7; break;

        // ── NOP (official and unofficial) ────────────────────────────────
        case 0xEA:                                        cyc = 2; break;
        case 0x1A: case 0x3A: case 0x5A: case 0x7A:
        case 0xDA: case 0xFA:                             cyc = 2; break;
        case 0x04: case 0x44: case 0x64: addr_zp();      cyc = 3; break;
        case 0x14: case 0x34: case 0x54: case 0x74:
        case 0xD4: case 0xF4: addr_zpx();                cyc = 4; break;
        case 0x0C: addr_abs();                            cyc = 4; break;
        case 0x1C: case 0x3C: case 0x5C: case 0x7C:
        case 0xDC: case 0xFC: addr_abx(page_cross);      cyc = 4 + page_cross; break;
        case 0x80: addr_imm();                            cyc = 2; break;

        // ── ORA ──────────────────────────────────────────────────────────
        case 0x09: addr = addr_imm();       op_ora(addr); cyc = 2; break;
        case 0x05: addr = addr_zp();        op_ora(addr); cyc = 3; break;
        case 0x15: addr = addr_zpx();       op_ora(addr); cyc = 4; break;
        case 0x0D: addr = addr_abs();       op_ora(addr); cyc = 4; break;
        case 0x1D: addr = addr_abx(page_cross); op_ora(addr); cyc = 4 + page_cross; break;
        case 0x19: addr = addr_aby(page_cross); op_ora(addr); cyc = 4 + page_cross; break;
        case 0x01: addr = addr_izx();       op_ora(addr); cyc = 6; break;
        case 0x11: addr = addr_izy(page_cross); op_ora(addr); cyc = 5 + page_cross; break;

        // ── Stack ops ────────────────────────────────────────────────────
        case 0x48: op_pha(); cyc = 3; break;
        case 0x08: op_php(); cyc = 3; break;
        case 0x68: op_pla(); cyc = 4; break;
        case 0x28: op_plp(); cyc = 4; break;

        // ── ROL ──────────────────────────────────────────────────────────
        case 0x2A: a = op_rol(a); cyc = 2; break;
        case 0x26: addr = addr_zp();  op_rol_m(addr); cyc = 5; break;
        case 0x36: addr = addr_zpx(); op_rol_m(addr); cyc = 6; break;
        case 0x2E: addr = addr_abs(); op_rol_m(addr); cyc = 6; break;
        case 0x3E: addr = addr_abx(page_cross); op_rol_m(addr); cyc = 7; break;

        // ── ROR ──────────────────────────────────────────────────────────
        case 0x6A: a = op_ror(a); cyc = 2; break;
        case 0x66: addr = addr_zp();  op_ror_m(addr); cyc = 5; break;
        case 0x76: addr = addr_zpx(); op_ror_m(addr); cyc = 6; break;
        case 0x6E: addr = addr_abs(); op_ror_m(addr); cyc = 6; break;
        case 0x7E: addr = addr_abx(page_cross); op_ror_m(addr); cyc = 7; break;

        // ── RTI / RTS ────────────────────────────────────────────────────
        case 0x40: op_rti(); cyc = 6; break;
        case 0x60: op_rts(); cyc = 6; break;

        // ── SBC ──────────────────────────────────────────────────────────
        case 0xE9: addr = addr_imm();       op_sbc(addr); cyc = 2; break;
        case 0xEB: addr = addr_imm();       op_sbc(addr); cyc = 2; break; // unofficial
        case 0xE5: addr = addr_zp();        op_sbc(addr); cyc = 3; break;
        case 0xF5: addr = addr_zpx();       op_sbc(addr); cyc = 4; break;
        case 0xED: addr = addr_abs();       op_sbc(addr); cyc = 4; break;
        case 0xFD: addr = addr_abx(page_cross); op_sbc(addr); cyc = 4 + page_cross; break;
        case 0xF9: addr = addr_aby(page_cross); op_sbc(addr); cyc = 4 + page_cross; break;
        case 0xE1: addr = addr_izx();       op_sbc(addr); cyc = 6; break;
        case 0xF1: addr = addr_izy(page_cross); op_sbc(addr); cyc = 5 + page_cross; break;

        // ── SEC / SED / SEI ──────────────────────────────────────────────
        case 0x38: op_sec(); cyc = 2; break;
        case 0xF8: op_sed(); cyc = 2; break;
        case 0x78: op_sei(); cyc = 2; break;

        // ── STA ──────────────────────────────────────────────────────────
        case 0x85: addr = addr_zp();        op_sta(addr); cyc = 3; break;
        case 0x95: addr = addr_zpx();       op_sta(addr); cyc = 4; break;
        case 0x8D: addr = addr_abs();       op_sta(addr); cyc = 4; break;
        case 0x9D: addr = addr_abx(page_cross); op_sta(addr); cyc = 5; break;
        case 0x99: addr = addr_aby(page_cross); op_sta(addr); cyc = 5; break;
        case 0x81: addr = addr_izx();       op_sta(addr); cyc = 6; break;
        case 0x91: addr = addr_izy(page_cross); op_sta(addr); cyc = 6; break;

        // ── STX ──────────────────────────────────────────────────────────
        case 0x86: addr = addr_zp();  op_stx(addr); cyc = 3; break;
        case 0x96: addr = addr_zpy(); op_stx(addr); cyc = 4; break;
        case 0x8E: addr = addr_abs(); op_stx(addr); cyc = 4; break;

        // ── STY ──────────────────────────────────────────────────────────
        case 0x84: addr = addr_zp();  op_sty(addr); cyc = 3; break;
        case 0x94: addr = addr_zpx(); op_sty(addr); cyc = 4; break;
        case 0x8C: addr = addr_abs(); op_sty(addr); cyc = 4; break;

        // ── Register transfers ───────────────────────────────────────────
        case 0xAA: op_tax(); cyc = 2; break;
        case 0xA8: op_tay(); cyc = 2; break;
        case 0x8A: op_txa(); cyc = 2; break;
        case 0x98: op_tya(); cyc = 2; break;
        case 0xBA: op_tsx(); cyc = 2; break;
        case 0x9A: op_txs(); cyc = 2; break;

        // ── Unofficial: LAX ──────────────────────────────────────────────
        case 0xA3: addr = addr_izx();       op_lax(addr); cyc = 6; break;
        case 0xA7: addr = addr_zp();        op_lax(addr); cyc = 3; break;
        case 0xAF: addr = addr_abs();       op_lax(addr); cyc = 4; break;
        case 0xB3: addr = addr_izy(page_cross); op_lax(addr); cyc = 5 + page_cross; break;
        case 0xB7: addr = addr_zpy();       op_lax(addr); cyc = 4; break;
        case 0xBF: addr = addr_aby(page_cross); op_lax(addr); cyc = 4 + page_cross; break;

        // ── Unofficial: SAX ──────────────────────────────────────────────
        case 0x83: addr = addr_izx(); op_sax(addr); cyc = 6; break;
        case 0x87: addr = addr_zp();  op_sax(addr); cyc = 3; break;
        case 0x8F: addr = addr_abs(); op_sax(addr); cyc = 4; break;
        case 0x97: addr = addr_zpy(); op_sax(addr); cyc = 4; break;

        // ── Unofficial: DCP ──────────────────────────────────────────────
        case 0xC3: addr = addr_izx();       op_dcp(addr); cyc = 8; break;
        case 0xC7: addr = addr_zp();        op_dcp(addr); cyc = 5; break;
        case 0xCF: addr = addr_abs();       op_dcp(addr); cyc = 6; break;
        case 0xD3: addr = addr_izy(page_cross); op_dcp(addr); cyc = 8; break;
        case 0xD7: addr = addr_zpx();       op_dcp(addr); cyc = 6; break;
        case 0xDB: addr = addr_aby(page_cross); op_dcp(addr); cyc = 7; break;
        case 0xDF: addr = addr_abx(page_cross); op_dcp(addr); cyc = 7; break;

        // ── Unofficial: ISB ──────────────────────────────────────────────
        case 0xE3: addr = addr_izx();       op_isb(addr); cyc = 8; break;
        case 0xE7: addr = addr_zp();        op_isb(addr); cyc = 5; break;
        case 0xEF: addr = addr_abs();       op_isb(addr); cyc = 6; break;
        case 0xF3: addr = addr_izy(page_cross); op_isb(addr); cyc = 8; break;
        case 0xF7: addr = addr_zpx();       op_isb(addr); cyc = 6; break;
        case 0xFB: addr = addr_aby(page_cross); op_isb(addr); cyc = 7; break;
        case 0xFF: addr = addr_abx(page_cross); op_isb(addr); cyc = 7; break;

        // ── Unofficial: SLO ──────────────────────────────────────────────
        case 0x03: addr = addr_izx();       op_slo(addr); cyc = 8; break;
        case 0x07: addr = addr_zp();        op_slo(addr); cyc = 5; break;
        case 0x0F: addr = addr_abs();       op_slo(addr); cyc = 6; break;
        case 0x13: addr = addr_izy(page_cross); op_slo(addr); cyc = 8; break;
        case 0x17: addr = addr_zpx();       op_slo(addr); cyc = 6; break;
        case 0x1B: addr = addr_aby(page_cross); op_slo(addr); cyc = 7; break;
        case 0x1F: addr = addr_abx(page_cross); op_slo(addr); cyc = 7; break;

        // ── Unofficial: RLA ──────────────────────────────────────────────
        case 0x23: addr = addr_izx();       op_rla(addr); cyc = 8; break;
        case 0x27: addr = addr_zp();        op_rla(addr); cyc = 5; break;
        case 0x2F: addr = addr_abs();       op_rla(addr); cyc = 6; break;
        case 0x33: addr = addr_izy(page_cross); op_rla(addr); cyc = 8; break;
        case 0x37: addr = addr_zpx();       op_rla(addr); cyc = 6; break;
        case 0x3B: addr = addr_aby(page_cross); op_rla(addr); cyc = 7; break;
        case 0x3F: addr = addr_abx(page_cross); op_rla(addr); cyc = 7; break;

        // ── Unofficial: SRE ──────────────────────────────────────────────
        case 0x43: addr = addr_izx();       op_sre(addr); cyc = 8; break;
        case 0x47: addr = addr_zp();        op_sre(addr); cyc = 5; break;
        case 0x4F: addr = addr_abs();       op_sre(addr); cyc = 6; break;
        case 0x53: addr = addr_izy(page_cross); op_sre(addr); cyc = 8; break;
        case 0x57: addr = addr_zpx();       op_sre(addr); cyc = 6; break;
        case 0x5B: addr = addr_aby(page_cross); op_sre(addr); cyc = 7; break;
        case 0x5F: addr = addr_abx(page_cross); op_sre(addr); cyc = 7; break;

        // ── Unofficial: RRA ──────────────────────────────────────────────
        case 0x63: addr = addr_izx();       op_rra(addr); cyc = 8; break;
        case 0x67: addr = addr_zp();        op_rra(addr); cyc = 5; break;
        case 0x6F: addr = addr_abs();       op_rra(addr); cyc = 6; break;
        case 0x73: addr = addr_izy(page_cross); op_rra(addr); cyc = 8; break;
        case 0x77: addr = addr_zpx();       op_rra(addr); cyc = 6; break;
        case 0x7B: addr = addr_aby(page_cross); op_rra(addr); cyc = 7; break;
        case 0x7F: addr = addr_abx(page_cross); op_rra(addr); cyc = 7; break;

        default:
            // Unknown opcode – treat as NOP (1 cycle)
            cyc = 1;
            break;
    }

    total_cycles += cyc;
    return cyc;
}
