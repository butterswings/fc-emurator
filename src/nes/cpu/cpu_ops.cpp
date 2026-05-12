#include "cpu.h"

// ── Load / Store ──────────────────────────────────────────────────────────

void CPU::op_lda(uint16_t addr) { a = read(addr); set_nz(a); }
void CPU::op_ldx(uint16_t addr) { x = read(addr); set_nz(x); }
void CPU::op_ldy(uint16_t addr) { y = read(addr); set_nz(y); }
void CPU::op_sta(uint16_t addr) { write(addr, a); }
void CPU::op_stx(uint16_t addr) { write(addr, x); }
void CPU::op_sty(uint16_t addr) { write(addr, y); }

// ── Register transfers ────────────────────────────────────────────────────

void CPU::op_tax() { x = a; set_nz(x); }
void CPU::op_tay() { y = a; set_nz(y); }
void CPU::op_txa() { a = x; set_nz(a); }
void CPU::op_tya() { a = y; set_nz(a); }
void CPU::op_tsx() { x = sp; set_nz(x); }
void CPU::op_txs() { sp = x; }

// ── Stack ─────────────────────────────────────────────────────────────────

void CPU::op_pha() { push(a); }
void CPU::op_php() {
    // PHP always pushes with B and U set
    push(get_p() | 0x30);
}
void CPU::op_pla() { a = pop(); set_nz(a); }
void CPU::op_plp() {
    // Bit 4 (B) and bit 5 (U) are ignored when pulled from stack
    set_p((pop() & 0xCF) | 0x20);
}

// ── Arithmetic ────────────────────────────────────────────────────────────

void CPU::op_adc(uint16_t addr) {
    uint8_t  val    = read(addr);
    uint16_t result = (uint16_t)a + val + p.c;
    p.c = (result > 0xFF) ? 1 : 0;
    p.v = ((~(a ^ val) & (a ^ (uint8_t)result)) & 0x80) ? 1 : 0;
    a   = (uint8_t)result;
    set_nz(a);
}

void CPU::op_sbc(uint16_t addr) {
    uint8_t  val    = read(addr) ^ 0xFF; // XOR inverts for subtraction
    uint16_t result = (uint16_t)a + val + p.c;
    p.c = (result > 0xFF) ? 1 : 0;
    p.v = ((~(a ^ val) & (a ^ (uint8_t)result)) & 0x80) ? 1 : 0;
    a   = (uint8_t)result;
    set_nz(a);
}

// ── Logical ───────────────────────────────────────────────────────────────

void CPU::op_and(uint16_t addr) { a &= read(addr); set_nz(a); }
void CPU::op_eor(uint16_t addr) { a ^= read(addr); set_nz(a); }
void CPU::op_ora(uint16_t addr) { a |= read(addr); set_nz(a); }

// ── Shifts / Rotates ──────────────────────────────────────────────────────

uint8_t CPU::op_asl(uint8_t val) {
    p.c = (val & 0x80) ? 1 : 0;
    val <<= 1;
    set_nz(val);
    return val;
}
void CPU::op_asl_m(uint16_t addr) { write(addr, op_asl(read(addr))); }

uint8_t CPU::op_lsr(uint8_t val) {
    p.c = val & 0x01;
    val >>= 1;
    set_nz(val);
    return val;
}
void CPU::op_lsr_m(uint16_t addr) { write(addr, op_lsr(read(addr))); }

uint8_t CPU::op_rol(uint8_t val) {
    uint8_t old_c = p.c;
    p.c = (val & 0x80) ? 1 : 0;
    val = (val << 1) | old_c;
    set_nz(val);
    return val;
}
void CPU::op_rol_m(uint16_t addr) { write(addr, op_rol(read(addr))); }

uint8_t CPU::op_ror(uint8_t val) {
    uint8_t old_c = p.c;
    p.c = val & 0x01;
    val = (val >> 1) | (old_c << 7);
    set_nz(val);
    return val;
}
void CPU::op_ror_m(uint16_t addr) { write(addr, op_ror(read(addr))); }

// ── Increments / Decrements ───────────────────────────────────────────────

void CPU::op_inc(uint16_t addr) { uint8_t v = read(addr) + 1; write(addr, v); set_nz(v); }
void CPU::op_dec(uint16_t addr) { uint8_t v = read(addr) - 1; write(addr, v); set_nz(v); }
void CPU::op_inx() { x++; set_nz(x); }
void CPU::op_iny() { y++; set_nz(y); }
void CPU::op_dex() { x--; set_nz(x); }
void CPU::op_dey() { y--; set_nz(y); }

// ── Comparisons ───────────────────────────────────────────────────────────

// Internal helper: compare reg against memory at addr and set C/Z/N flags.
static inline void compare_flags(CPU::Flags& p, uint8_t reg, uint8_t val) {
    uint8_t diff = reg - val;
    p.c = (reg >= val) ? 1 : 0;
    p.z = (reg == val) ? 1 : 0;
    p.n = (diff & 0x80) ? 1 : 0;
}

void CPU::op_cmp(uint16_t addr) { compare_flags(p, a, read(addr)); }
void CPU::op_cpx(uint16_t addr) { compare_flags(p, x, read(addr)); }
void CPU::op_cpy(uint16_t addr) { compare_flags(p, y, read(addr)); }

// ── Bit test ──────────────────────────────────────────────────────────────

void CPU::op_bit(uint16_t addr) {
    uint8_t val = read(addr);
    p.z = ((a & val) == 0) ? 1 : 0;
    p.v = (val >> 6) & 1;
    p.n = (val >> 7) & 1;
}

// ── Branches ─────────────────────────────────────────────────────────────
// Returns 1 if taken (no page cross), 2 if taken (page cross), else 0.

int CPU::branch_if(bool cond) {
    int8_t offset = (int8_t)fetch_byte(); // always consume the offset byte
    if (!cond) return 0;
    uint16_t old_pc = pc;
    pc += offset;
    return ((old_pc & 0xFF00) != (pc & 0xFF00)) ? 2 : 1;
}

int CPU::op_bcc() { return branch_if(!p.c); }
int CPU::op_bcs() { return branch_if( p.c); }
int CPU::op_beq() { return branch_if( p.z); }
int CPU::op_bmi() { return branch_if( p.n); }
int CPU::op_bne() { return branch_if(!p.z); }
int CPU::op_bpl() { return branch_if(!p.n); }
int CPU::op_bvc() { return branch_if(!p.v); }
int CPU::op_bvs() { return branch_if( p.v); }

// ── Jumps / Calls / Returns ───────────────────────────────────────────────

void CPU::op_jmp(uint16_t addr) { pc = addr; }

void CPU::op_jsr(uint16_t addr) {
    push16(pc - 1); // push return address – 1
    pc = addr;
}

void CPU::op_rts() {
    pc = pop16() + 1;
}

void CPU::op_rti() {
    set_p((pop() & 0xCF) | 0x20); // ignore B flag, keep U
    pc = pop16();
}

void CPU::op_brk() {
    pc++; // BRK is a 2-byte instruction; skip padding byte
    service_interrupt(0xFFFE, true);
}

// ── Flag operations ───────────────────────────────────────────────────────

void CPU::op_clc() { p.c = 0; }
void CPU::op_cld() { p.d = 0; }
void CPU::op_cli() { p.i = 0; }
void CPU::op_clv() { p.v = 0; }
void CPU::op_sec() { p.c = 1; }
void CPU::op_sed() { p.d = 1; }
void CPU::op_sei() { p.i = 1; }
void CPU::op_nop() {}

// ── Unofficial opcodes ────────────────────────────────────────────────────

// LAX: LDA + TAX
void CPU::op_lax(uint16_t addr) {
    a = x = read(addr);
    set_nz(a);
}

// SAX: Store A AND X
void CPU::op_sax(uint16_t addr) {
    write(addr, a & x);
}

// DCP: DEC then CMP
void CPU::op_dcp(uint16_t addr) {
    uint8_t val = read(addr) - 1;
    write(addr, val);
    compare_flags(p, a, val);
}

// ISB: INC then SBC
void CPU::op_isb(uint16_t addr) {
    uint8_t val = read(addr) + 1;
    write(addr, val);
    // SBC with already-incremented val
    val ^= 0xFF;
    uint16_t result = (uint16_t)a + val + p.c;
    p.c = (result > 0xFF) ? 1 : 0;
    p.v = ((~(a ^ val) & (a ^ (uint8_t)result)) & 0x80) ? 1 : 0;
    a   = (uint8_t)result;
    set_nz(a);
}

// SLO: ASL then ORA
void CPU::op_slo(uint16_t addr) {
    uint8_t val = op_asl(read(addr));
    write(addr, val);
    a |= val;
    set_nz(a);
}

// RLA: ROL then AND
void CPU::op_rla(uint16_t addr) {
    uint8_t val = op_rol(read(addr));
    write(addr, val);
    a &= val;
    set_nz(a);
}

// SRE: LSR then EOR
void CPU::op_sre(uint16_t addr) {
    uint8_t val = op_lsr(read(addr));
    write(addr, val);
    a ^= val;
    set_nz(a);
}

// RRA: ROR then ADC
void CPU::op_rra(uint16_t addr) {
    uint8_t val = op_ror(read(addr));
    write(addr, val);
    uint16_t result = (uint16_t)a + val + p.c;
    p.c = (result > 0xFF) ? 1 : 0;
    p.v = ((~(a ^ val) & (a ^ (uint8_t)result)) & 0x80) ? 1 : 0;
    a   = (uint8_t)result;
    set_nz(a);
}
