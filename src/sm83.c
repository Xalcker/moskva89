#include "sm83.h"

#include <stdio.h>
#include <stdlib.h>

#define FZ 0x80
#define FN 0x40
#define FH 0x20
#define FC 0x10

#define RD(a)    cpu->read(cpu->ctx, (u16)(a))
#define WR(a, v) cpu->write(cpu->ctx, (u16)(a), (u8)(v))

static u16 get_bc(SM83 *cpu) { return (u16)(cpu->b << 8 | cpu->c); }
static u16 get_de(SM83 *cpu) { return (u16)(cpu->d << 8 | cpu->e); }
static u16 get_hl(SM83 *cpu) { return (u16)(cpu->h << 8 | cpu->l); }
static void set_bc(SM83 *cpu, u16 v) { cpu->b = v >> 8; cpu->c = v & 0xFF; }
static void set_de(SM83 *cpu, u16 v) { cpu->d = v >> 8; cpu->e = v & 0xFF; }
static void set_hl(SM83 *cpu, u16 v) { cpu->h = v >> 8; cpu->l = v & 0xFF; }

static u8 fetch8(SM83 *cpu) { return RD(cpu->pc++); }

static u16 fetch16(SM83 *cpu)
{
    u8 lo = fetch8(cpu);
    return (u16)(lo | fetch8(cpu) << 8);
}

static void push16(SM83 *cpu, u16 v)
{
    WR(--cpu->sp, v >> 8);
    WR(--cpu->sp, v & 0xFF);
}

static u16 pop16(SM83 *cpu)
{
    u8 lo = RD(cpu->sp++);
    return (u16)(lo | RD(cpu->sp++) << 8);
}

/* Registros por índice de 3 bits: B C D E H L (HL) A */
static u8 get_r(SM83 *cpu, int i)
{
    switch (i) {
    case 0: return cpu->b;
    case 1: return cpu->c;
    case 2: return cpu->d;
    case 3: return cpu->e;
    case 4: return cpu->h;
    case 5: return cpu->l;
    case 6: return RD(get_hl(cpu));
    default: return cpu->a;
    }
}

static void set_r(SM83 *cpu, int i, u8 v)
{
    switch (i) {
    case 0: cpu->b = v; break;
    case 1: cpu->c = v; break;
    case 2: cpu->d = v; break;
    case 3: cpu->e = v; break;
    case 4: cpu->h = v; break;
    case 5: cpu->l = v; break;
    case 6: WR(get_hl(cpu), v); break;
    default: cpu->a = v; break;
    }
}

/* Pares de 16 bits por índice: BC DE HL SP */
static u16 get_rr(SM83 *cpu, int i)
{
    switch (i) {
    case 0: return get_bc(cpu);
    case 1: return get_de(cpu);
    case 2: return get_hl(cpu);
    default: return cpu->sp;
    }
}

static void set_rr(SM83 *cpu, int i, u16 v)
{
    switch (i) {
    case 0: set_bc(cpu, v); break;
    case 1: set_de(cpu, v); break;
    case 2: set_hl(cpu, v); break;
    default: cpu->sp = v; break;
    }
}

static int cond(SM83 *cpu, int i)
{
    switch (i) {
    case 0: return !(cpu->f & FZ);
    case 1: return  (cpu->f & FZ) != 0;
    case 2: return !(cpu->f & FC);
    default: return (cpu->f & FC) != 0;
    }
}

/* ALU: ADD ADC SUB SBC AND XOR OR CP */
static void alu(SM83 *cpu, int op, u8 v)
{
    u8 a = cpu->a;
    int carry = (cpu->f & FC) ? 1 : 0;
    int r;

    switch (op) {
    case 0: /* ADD */
    case 1: /* ADC */
        if (op == 0) carry = 0;
        r = a + v + carry;
        cpu->f = (u8)(((r & 0xFF) ? 0 : FZ) |
                      (((a & 0xF) + (v & 0xF) + carry) > 0xF ? FH : 0) |
                      (r > 0xFF ? FC : 0));
        cpu->a = (u8)r;
        break;
    case 2: /* SUB */
    case 3: /* SBC */
    case 7: /* CP */
        if (op != 3) carry = 0;
        r = a - v - carry;
        cpu->f = (u8)(((r & 0xFF) ? 0 : FZ) | FN |
                      (((a & 0xF) - (v & 0xF) - carry) < 0 ? FH : 0) |
                      (r < 0 ? FC : 0));
        if (op != 7) cpu->a = (u8)r;
        break;
    case 4: /* AND */
        cpu->a = a & v;
        cpu->f = (u8)((cpu->a ? 0 : FZ) | FH);
        break;
    case 5: /* XOR */
        cpu->a = a ^ v;
        cpu->f = cpu->a ? 0 : FZ;
        break;
    default: /* OR */
        cpu->a = a | v;
        cpu->f = cpu->a ? 0 : FZ;
        break;
    }
}

static u8 inc8(SM83 *cpu, u8 v)
{
    u8 r = (u8)(v + 1);
    cpu->f = (u8)((cpu->f & FC) | (r ? 0 : FZ) | ((v & 0xF) == 0xF ? FH : 0));
    return r;
}

static u8 dec8(SM83 *cpu, u8 v)
{
    u8 r = (u8)(v - 1);
    cpu->f = (u8)((cpu->f & FC) | FN | (r ? 0 : FZ) | ((v & 0xF) == 0 ? FH : 0));
    return r;
}

static u16 add_sp_e(SM83 *cpu, int8_t e)
{
    u16 sp = cpu->sp;
    cpu->f = (u8)((((sp & 0xF) + ((u8)e & 0xF)) > 0xF ? FH : 0) |
                  (((sp & 0xFF) + (u8)e) > 0xFF ? FC : 0));
    return (u16)(sp + e);
}

/* Instrucciones con prefijo CB */
static int step_cb(SM83 *cpu)
{
    u8 op = fetch8(cpu);
    int reg = op & 7, bit = (op >> 3) & 7;
    u8 v = get_r(cpu, reg), r = v;
    u8 c;

    switch (op >> 6) {
    case 0: /* rotaciones y corrimientos */
        switch (bit) {
        case 0: c = v >> 7; r = (u8)(v << 1 | c); break;                        /* RLC */
        case 1: c = v & 1;  r = (u8)(v >> 1 | c << 7); break;                   /* RRC */
        case 2: c = v >> 7; r = (u8)(v << 1 | ((cpu->f & FC) ? 1 : 0)); break;  /* RL */
        case 3: c = v & 1;  r = (u8)(v >> 1 | ((cpu->f & FC) ? 0x80 : 0)); break; /* RR */
        case 4: c = v >> 7; r = (u8)(v << 1); break;                            /* SLA */
        case 5: c = v & 1;  r = (u8)((v >> 1) | (v & 0x80)); break;             /* SRA */
        case 6: c = 0;      r = (u8)(v << 4 | v >> 4); break;                   /* SWAP */
        default: c = v & 1; r = v >> 1; break;                                  /* SRL */
        }
        cpu->f = (u8)((r ? 0 : FZ) | (c ? FC : 0));
        set_r(cpu, reg, r);
        return reg == 6 ? 16 : 8;
    case 1: /* BIT */
        cpu->f = (u8)((cpu->f & FC) | FH | ((v >> bit) & 1 ? 0 : FZ));
        return reg == 6 ? 12 : 8;
    case 2: /* RES */
        set_r(cpu, reg, v & ~(1 << bit));
        return reg == 6 ? 16 : 8;
    default: /* SET */
        set_r(cpu, reg, v | (1 << bit));
        return reg == 6 ? 16 : 8;
    }
}

int sm83_step(SM83 *cpu)
{
    if (cpu->ei_delay) {
        cpu->ei_delay = 0;
        cpu->ime = 1;
    }
    if (cpu->halted)
        return 4;

    u16 at = cpu->pc;
    u8 op = fetch8(cpu);

    /* LD r, r' */
    if (op >= 0x40 && op < 0x80) {
        if (op == 0x76) {   /* HALT */
            cpu->halted = 1;
            return 4;
        }
        set_r(cpu, (op >> 3) & 7, get_r(cpu, op & 7));
        return ((op & 7) == 6 || ((op >> 3) & 7) == 6) ? 8 : 4;
    }

    /* ALU A, r */
    if (op >= 0x80 && op < 0xC0) {
        alu(cpu, (op >> 3) & 7, get_r(cpu, op & 7));
        return (op & 7) == 6 ? 8 : 4;
    }

    switch (op) {
    case 0x00: return 4;                                            /* NOP */
    case 0x10: fetch8(cpu); return 4;                               /* STOP */

    case 0x01: case 0x11: case 0x21: case 0x31:                     /* LD rr, nn */
        set_rr(cpu, op >> 4, fetch16(cpu));
        return 12;
    case 0x03: case 0x13: case 0x23: case 0x33:                     /* INC rr */
        set_rr(cpu, op >> 4, (u16)(get_rr(cpu, op >> 4) + 1));
        return 8;
    case 0x0B: case 0x1B: case 0x2B: case 0x3B:                     /* DEC rr */
        set_rr(cpu, op >> 4, (u16)(get_rr(cpu, op >> 4) - 1));
        return 8;
    case 0x09: case 0x19: case 0x29: case 0x39: {                   /* ADD HL, rr */
        u16 hl = get_hl(cpu), v = get_rr(cpu, op >> 4);
        u32 r = (u32)hl + v;
        cpu->f = (u8)((cpu->f & FZ) |
                      (((hl & 0xFFF) + (v & 0xFFF)) > 0xFFF ? FH : 0) |
                      (r > 0xFFFF ? FC : 0));
        set_hl(cpu, (u16)r);
        return 8;
    }

    case 0x02: WR(get_bc(cpu), cpu->a); return 8;                   /* LD (BC), A */
    case 0x12: WR(get_de(cpu), cpu->a); return 8;                   /* LD (DE), A */
    case 0x0A: cpu->a = RD(get_bc(cpu)); return 8;                  /* LD A, (BC) */
    case 0x1A: cpu->a = RD(get_de(cpu)); return 8;                  /* LD A, (DE) */
    case 0x22: { u16 hl = get_hl(cpu); WR(hl, cpu->a); set_hl(cpu, hl + 1); return 8; }
    case 0x32: { u16 hl = get_hl(cpu); WR(hl, cpu->a); set_hl(cpu, hl - 1); return 8; }
    case 0x2A: { u16 hl = get_hl(cpu); cpu->a = RD(hl); set_hl(cpu, hl + 1); return 8; }
    case 0x3A: { u16 hl = get_hl(cpu); cpu->a = RD(hl); set_hl(cpu, hl - 1); return 8; }

    case 0x04: case 0x0C: case 0x14: case 0x1C:                     /* INC r */
    case 0x24: case 0x2C: case 0x34: case 0x3C: {
        int r = (op >> 3) & 7;
        set_r(cpu, r, inc8(cpu, get_r(cpu, r)));
        return r == 6 ? 12 : 4;
    }
    case 0x05: case 0x0D: case 0x15: case 0x1D:                     /* DEC r */
    case 0x25: case 0x2D: case 0x35: case 0x3D: {
        int r = (op >> 3) & 7;
        set_r(cpu, r, dec8(cpu, get_r(cpu, r)));
        return r == 6 ? 12 : 4;
    }
    case 0x06: case 0x0E: case 0x16: case 0x1E:                     /* LD r, n */
    case 0x26: case 0x2E: case 0x36: case 0x3E: {
        int r = (op >> 3) & 7;
        set_r(cpu, r, fetch8(cpu));
        return r == 6 ? 12 : 8;
    }

    case 0x07: { u8 c = cpu->a >> 7; cpu->a = (u8)(cpu->a << 1 | c); cpu->f = c ? FC : 0; return 4; } /* RLCA */
    case 0x0F: { u8 c = cpu->a & 1; cpu->a = (u8)(cpu->a >> 1 | c << 7); cpu->f = c ? FC : 0; return 4; } /* RRCA */
    case 0x17: { u8 c = cpu->a >> 7; cpu->a = (u8)(cpu->a << 1 | ((cpu->f & FC) ? 1 : 0)); cpu->f = c ? FC : 0; return 4; } /* RLA */
    case 0x1F: { u8 c = cpu->a & 1; cpu->a = (u8)(cpu->a >> 1 | ((cpu->f & FC) ? 0x80 : 0)); cpu->f = c ? FC : 0; return 4; } /* RRA */

    case 0x08: {                                                    /* LD (nn), SP */
        u16 nn = fetch16(cpu);
        WR(nn, cpu->sp & 0xFF);
        WR(nn + 1, cpu->sp >> 8);
        return 20;
    }

    case 0x18: { int8_t e = (int8_t)fetch8(cpu); cpu->pc = (u16)(cpu->pc + e); return 12; } /* JR e */
    case 0x20: case 0x28: case 0x30: case 0x38: {                   /* JR cc, e */
        int8_t e = (int8_t)fetch8(cpu);
        if (!cond(cpu, (op >> 3) & 3)) return 8;
        cpu->pc = (u16)(cpu->pc + e);
        return 12;
    }

    case 0x27: {                                                    /* DAA */
        u8 a = cpu->a, adj = 0;
        int carry = (cpu->f & FC) != 0;
        if (cpu->f & FN) {
            if (cpu->f & FH) adj |= 0x06;
            if (carry) adj |= 0x60;
            a = (u8)(a - adj);
        } else {
            if ((cpu->f & FH) || (a & 0x0F) > 9) adj |= 0x06;
            if (carry || a > 0x99) { adj |= 0x60; carry = 1; }
            a = (u8)(a + adj);
        }
        cpu->a = a;
        cpu->f = (u8)((cpu->f & FN) | (a ? 0 : FZ) | (carry ? FC : 0));
        return 4;
    }
    case 0x2F: cpu->a = ~cpu->a; cpu->f |= FN | FH; return 4;      /* CPL */
    case 0x37: cpu->f = (u8)((cpu->f & FZ) | FC); return 4;        /* SCF */
    case 0x3F: cpu->f = (u8)((cpu->f & FZ) | ((cpu->f & FC) ? 0 : FC)); return 4; /* CCF */

    case 0xC0: case 0xC8: case 0xD0: case 0xD8:                     /* RET cc */
        if (!cond(cpu, (op >> 3) & 3)) return 8;
        cpu->pc = pop16(cpu);
        return 20;
    case 0xC9: cpu->pc = pop16(cpu); return 16;                     /* RET */
    case 0xD9: cpu->pc = pop16(cpu); cpu->ime = 1; return 16;       /* RETI */

    case 0xC1: case 0xD1: case 0xE1:                                /* POP rr */
        set_rr(cpu, (op >> 4) & 3, pop16(cpu));
        return 12;
    case 0xF1: {                                                    /* POP AF */
        u16 v = pop16(cpu);
        cpu->a = v >> 8;
        cpu->f = v & 0xF0;
        return 12;
    }
    case 0xC5: case 0xD5: case 0xE5:                                /* PUSH rr */
        push16(cpu, get_rr(cpu, (op >> 4) & 3));
        return 16;
    case 0xF5: push16(cpu, (u16)(cpu->a << 8 | cpu->f)); return 16; /* PUSH AF */

    case 0xC2: case 0xCA: case 0xD2: case 0xDA: {                   /* JP cc, nn */
        u16 nn = fetch16(cpu);
        if (!cond(cpu, (op >> 3) & 3)) return 12;
        cpu->pc = nn;
        return 16;
    }
    case 0xC3: cpu->pc = fetch16(cpu); return 16;                   /* JP nn */
    case 0xE9: cpu->pc = get_hl(cpu); return 4;                     /* JP HL */

    case 0xC4: case 0xCC: case 0xD4: case 0xDC: {                   /* CALL cc, nn */
        u16 nn = fetch16(cpu);
        if (!cond(cpu, (op >> 3) & 3)) return 12;
        push16(cpu, cpu->pc);
        cpu->pc = nn;
        return 24;
    }
    case 0xCD: {                                                    /* CALL nn */
        u16 nn = fetch16(cpu);
        push16(cpu, cpu->pc);
        cpu->pc = nn;
        return 24;
    }

    case 0xC7: case 0xCF: case 0xD7: case 0xDF:                     /* RST */
    case 0xE7: case 0xEF: case 0xF7: case 0xFF:
        push16(cpu, cpu->pc);
        cpu->pc = op & 0x38;
        return 16;

    case 0xC6: case 0xCE: case 0xD6: case 0xDE:                     /* ALU A, n */
    case 0xE6: case 0xEE: case 0xF6: case 0xFE:
        alu(cpu, (op >> 3) & 7, fetch8(cpu));
        return 8;

    case 0xCB: return step_cb(cpu);

    case 0xE0: WR(0xFF00 + fetch8(cpu), cpu->a); return 12;         /* LDH (n), A */
    case 0xF0: cpu->a = RD(0xFF00 + fetch8(cpu)); return 12;        /* LDH A, (n) */
    case 0xE2: WR(0xFF00 + cpu->c, cpu->a); return 8;               /* LD (C), A */
    case 0xF2: cpu->a = RD(0xFF00 + cpu->c); return 8;              /* LD A, (C) */
    case 0xEA: WR(fetch16(cpu), cpu->a); return 16;                 /* LD (nn), A */
    case 0xFA: cpu->a = RD(fetch16(cpu)); return 16;                /* LD A, (nn) */

    case 0xE8: cpu->sp = add_sp_e(cpu, (int8_t)fetch8(cpu)); return 16;          /* ADD SP, e */
    case 0xF8: set_hl(cpu, add_sp_e(cpu, (int8_t)fetch8(cpu))); return 12;       /* LD HL, SP+e */
    case 0xF9: cpu->sp = get_hl(cpu); return 8;                                  /* LD SP, HL */

    case 0xF3: cpu->ime = 0; cpu->ei_delay = 0; return 4;           /* DI */
    case 0xFB: cpu->ei_delay = 1; return 4;                         /* EI */

    default:
        fprintf(stderr, "[sm83] opcode inválido $%02X en $%04X\n", op, at);
        cpu->pc = at;
        cpu->halted = 1;
        return 4;
    }
}

int sm83_interrupt(SM83 *cpu, u16 vector)
{
    cpu->halted = 0;
    cpu->ime = 0;
    cpu->ei_delay = 0;
    push16(cpu, cpu->pc);
    cpu->pc = vector;
    return 20;
}

/* Dirección de retorno centinela: la zona no usable de OAM nunca se ejecuta */
#define CALL_SENTINEL 0xFEA0

u32 sm83_call(SM83 *cpu, u16 addr)
{
    u32 cycles = 24;
    u16 sp = cpu->sp;

    push16(cpu, CALL_SENTINEL);
    cpu->pc = addr;
    while (cpu->pc != CALL_SENTINEL || cpu->sp != sp) {
        if (cpu->halted) {
            fprintf(stderr, "[sm83] la rutina $%04X se detuvo en $%04X\n", addr, cpu->pc);
            break;
        }
        cycles += (u32)sm83_step(cpu);
    }
    cpu->halted = 0;
    return cycles;
}
