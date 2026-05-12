#pragma once
#include <cstdint>
#include <string>

class Bus;

// MOS Technology 6502 CPU as used in the NES (2A03).
// The NES 2A03 has the decimal mode disabled; all other behaviour matches
// the standard 6502.
class CPU {
public:
    explicit CPU(Bus& bus);

    void reset();
    void irq();
    void nmi();

    // Execute one full instruction and return the number of cycles consumed.
    uint32_t step();

    // ── Registers (public for test/debug access) ────────────────────────
    uint8_t  a  = 0;   // Accumulator
    uint8_t  x  = 0;   // X index
    uint8_t  y  = 0;   // Y index
    uint8_t  sp = 0;   // Stack pointer
    uint16_t pc = 0;   // Program counter

    // Status flags packed in a struct for readability.
    struct Flags {
        uint8_t c : 1;  // Carry
        uint8_t z : 1;  // Zero
        uint8_t i : 1;  // Interrupt disable
        uint8_t d : 1;  // Decimal (always 0 on NES)
        uint8_t b : 1;  // Break
        uint8_t u : 1;  // Unused (always reads 1)
        uint8_t v : 1;  // Overflow
        uint8_t n : 1;  // Negative
    } p = {};

    uint64_t total_cycles = 0;  // cumulative CPU cycles (useful for sync)

    // Convert flags struct to/from the packed byte pushed to/from stack.
    uint8_t get_p() const;
    void    set_p(uint8_t val);

private:
    Bus& bus_;

    bool nmi_pending_ = false;
    bool irq_pending_ = false;

    // ── Memory helpers ───────────────────────────────────────────────────
    uint8_t  read(uint16_t addr);
    void     write(uint16_t addr, uint8_t data);
    uint8_t  fetch_byte();      // read at PC, advance PC
    uint16_t fetch_word();      // read two bytes at PC, advance PC by 2
    uint16_t read_word(uint16_t addr);  // read two bytes from arbitrary addr

    // Stack helpers
    void     push(uint8_t val);
    uint8_t  pop();
    void     push16(uint16_t val);
    uint16_t pop16();

    // ── Flag helpers ─────────────────────────────────────────────────────
    void set_nz(uint8_t val);   // update N and Z based on val

    // ── Addressing modes (return effective address) ───────────────────────
    uint16_t addr_imm();
    uint16_t addr_zp();
    uint16_t addr_zpx();
    uint16_t addr_zpy();
    uint16_t addr_abs();
    uint16_t addr_abx(bool& page_cross);
    uint16_t addr_aby(bool& page_cross);
    uint16_t addr_ind();
    uint16_t addr_izx();
    uint16_t addr_izy(bool& page_cross);

    // ── Interrupt helpers ─────────────────────────────────────────────────
    void service_interrupt(uint16_t vector, bool is_brk);

    // ── Instructions (implemented in cpu_ops.cpp) ─────────────────────────
    // Load / Store
    void op_lda(uint16_t addr); void op_ldx(uint16_t addr); void op_ldy(uint16_t addr);
    void op_sta(uint16_t addr); void op_stx(uint16_t addr); void op_sty(uint16_t addr);

    // Register transfers
    void op_tax(); void op_tay(); void op_txa(); void op_tya();
    void op_tsx(); void op_txs();

    // Stack
    void op_pha(); void op_php(); void op_pla(); void op_plp();

    // Arithmetic
    void op_adc(uint16_t addr); void op_sbc(uint16_t addr);

    // Logical
    void op_and(uint16_t addr); void op_eor(uint16_t addr); void op_ora(uint16_t addr);

    // Shifts / Rotates (accumulator and memory variants)
    uint8_t op_asl(uint8_t val); void op_asl_m(uint16_t addr);
    uint8_t op_lsr(uint8_t val); void op_lsr_m(uint16_t addr);
    uint8_t op_rol(uint8_t val); void op_rol_m(uint16_t addr);
    uint8_t op_ror(uint8_t val); void op_ror_m(uint16_t addr);

    // Increments / Decrements
    void op_inc(uint16_t addr); void op_dec(uint16_t addr);
    void op_inx(); void op_iny(); void op_dex(); void op_dey();

    // Comparisons
    void op_cmp(uint16_t addr); void op_cpx(uint16_t addr); void op_cpy(uint16_t addr);

    // Bit test
    void op_bit(uint16_t addr);

    // Branches (return extra cycles consumed: 0=not taken, 1=taken, 2=taken+page-cross)
    int branch_if(bool cond);
    int op_bcc(); int op_bcs(); int op_beq(); int op_bmi();
    int op_bne(); int op_bpl(); int op_bvc(); int op_bvs();

    // Jumps / Calls / Returns
    void op_jmp(uint16_t addr);
    void op_jsr(uint16_t addr);
    void op_rts();
    void op_rti();
    void op_brk();

    // Flag operations
    void op_clc(); void op_cld(); void op_cli(); void op_clv();
    void op_sec(); void op_sed(); void op_sei();

    // NOP
    void op_nop();

    // Unofficial / illegal opcodes used by many games
    void op_dcp(uint16_t addr); void op_isb(uint16_t addr);
    void op_lax(uint16_t addr); void op_rla(uint16_t addr);
    void op_rra(uint16_t addr); void op_sax(uint16_t addr);
    void op_slo(uint16_t addr); void op_sre(uint16_t addr);
};
