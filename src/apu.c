#include "apu.h"

#include <string.h>

#define CPU_HZ 4194304.0

/* El estado vive en la instancia actual (ApuState en gb.h) */
#define apu (gb.apu)
typedef ApuChannel Channel;

#define REG(a) apu.regs[(a) - 0xFF10]

static const u8 duty_table[4][8] = {
    { 0, 0, 0, 0, 0, 0, 0, 1 },     /* 12.5 % */
    { 1, 0, 0, 0, 0, 0, 0, 1 },     /* 25 %   */
    { 1, 0, 0, 0, 0, 1, 1, 1 },     /* 50 %   */
    { 0, 1, 1, 1, 1, 1, 1, 0 },     /* 75 %   */
};

static const int noise_divisor[8] = { 8, 16, 32, 48, 64, 80, 96, 112 };

void apu_reset(void)
{
    memset(&apu, 0, sizeof apu);
    apu.seq_timer = 8192;
}

static int sweep_calc(Channel *c)
{
    int delta = c->shadow_freq >> c->sweep_shift;
    int f = c->sweep_negate ? c->shadow_freq - delta : c->shadow_freq + delta;
    if (f > 2047) c->on = 0;
    return f;
}

static void trigger(int n)
{
    Channel *c = &apu.ch[n];
    c->on = c->dac;
    if (c->length == 0)
        c->length = (n == 2) ? 256 : 64;

    switch (n) {
    case 0:
    case 1:
        c->timer = (2048 - c->freq) * 4;
        break;
    case 2:
        c->timer = (2048 - c->freq) * 2;
        c->position = 0;
        break;
    default:
        c->timer = noise_divisor[c->divisor] << c->clock_shift;
        c->lfsr = 0x7FFF;
        break;
    }

    if (n != 2) {
        u8 env = REG(0xFF12 + n * 5);
        c->volume = env >> 4;
        c->env_up = (env >> 3) & 1;
        c->env_period = env & 7;
        c->env_timer = c->env_period ? c->env_period : 8;
    }

    if (n == 0) {
        c->shadow_freq = c->freq;
        c->sweep_timer = c->sweep_period ? c->sweep_period : 8;
        c->sweep_enabled = c->sweep_period || c->sweep_shift;
        if (c->sweep_shift) sweep_calc(c);
    }
}

void apu_write(u16 a, u8 v)
{
    if (a < 0xFF10 || a > 0xFF3F) return;

    if (a == rNR52) {
        int on = (v & 0x80) != 0;
        if (!on && apu.power) {
            /* Apagar el APU borra todos los registros menos la wave RAM */
            memset(apu.regs, 0, 0x20);
            for (int i = 0; i < 4; i++) apu.ch[i].on = 0;
        }
        if (on && !apu.power) {
            apu.seq_step = 0;
            apu.seq_timer = 8192;
        }
        apu.power = on;
        REG(a) = v & 0x80;
        return;
    }
    if (a >= 0xFF30) {      /* Wave RAM */
        REG(a) = v;
        return;
    }
    if (!apu.power) return;

    REG(a) = v;
    Channel *c;
    switch (a) {
    case 0xFF10:
        c = &apu.ch[0];
        c->sweep_period = (v >> 4) & 7;
        c->sweep_negate = (v >> 3) & 1;
        c->sweep_shift = v & 7;
        break;
    case 0xFF11: case 0xFF16:
        c = &apu.ch[a == 0xFF11 ? 0 : 1];
        c->duty = v >> 6;
        c->length = 64 - (v & 0x3F);
        break;
    case 0xFF12: case 0xFF17: case 0xFF21:
        c = &apu.ch[a == 0xFF12 ? 0 : a == 0xFF17 ? 1 : 3];
        c->dac = (v & 0xF8) != 0;
        if (!c->dac) c->on = 0;
        break;
    case 0xFF13: case 0xFF18: case 0xFF1D:
        c = &apu.ch[(a - 0xFF13) / 5];
        c->freq = (c->freq & 0x700) | v;
        break;
    case 0xFF14: case 0xFF19: case 0xFF1E: case 0xFF23: {
        int n = (a - 0xFF14) / 5;
        c = &apu.ch[n];
        if (n != 3) c->freq = (c->freq & 0xFF) | ((v & 7) << 8);
        c->length_enable = (v >> 6) & 1;
        if (v & 0x80) trigger(n);
        break;
    }
    case 0xFF1A:
        c = &apu.ch[2];
        c->dac = (v & 0x80) != 0;
        if (!c->dac) c->on = 0;
        break;
    case 0xFF1B:
        apu.ch[2].length = 256 - v;
        break;
    case 0xFF1C:
        apu.ch[2].volume_code = (v >> 5) & 3;
        break;
    case 0xFF20:
        apu.ch[3].length = 64 - (v & 0x3F);
        break;
    case 0xFF22:
        c = &apu.ch[3];
        c->clock_shift = v >> 4;
        c->width7 = (v >> 3) & 1;
        c->divisor = v & 7;
        break;
    default:
        break;
    }
}

/* Frame sequencer: duración a 256 Hz, sweep a 128 Hz, envolvente a 64 Hz */
static void sequencer_step(void)
{
    int step = apu.seq_step;
    apu.seq_step = (step + 1) & 7;

    if ((step & 1) == 0) {
        for (int i = 0; i < 4; i++) {
            Channel *c = &apu.ch[i];
            if (c->length_enable && c->length > 0 && --c->length == 0)
                c->on = 0;
        }
    }

    if (step == 2 || step == 6) {
        Channel *c = &apu.ch[0];
        if (--c->sweep_timer <= 0) {
            c->sweep_timer = c->sweep_period ? c->sweep_period : 8;
            if (c->sweep_enabled && c->sweep_period) {
                int f = sweep_calc(c);
                if (f <= 2047 && c->sweep_shift) {
                    c->shadow_freq = f;
                    c->freq = f;
                    sweep_calc(c);
                }
            }
        }
    }

    if (step == 7) {
        static const int env_channels[3] = { 0, 1, 3 };
        for (int k = 0; k < 3; k++) {
            Channel *c = &apu.ch[env_channels[k]];
            if (!c->env_period) continue;
            if (--c->env_timer > 0) continue;
            c->env_timer = c->env_period;
            if (c->env_up && c->volume < 15) c->volume++;
            else if (!c->env_up && c->volume > 0) c->volume--;
        }
    }
}

/* Salida digital (0-15) de cada canal */
static int channel_output(int n)
{
    Channel *c = &apu.ch[n];
    if (!c->on) return 0;
    switch (n) {
    case 0:
    case 1:
        return duty_table[c->duty][c->step] ? c->volume : 0;
    case 2: {
        u8 byte = REG(0xFF30 + c->position / 2);
        int sample = (c->position & 1) ? (byte & 0x0F) : (byte >> 4);
        static const int shift[4] = { 4, 0, 1, 2 };
        return sample >> shift[c->volume_code];
    }
    default:
        return (c->lfsr & 1) ? 0 : c->volume;
    }
}

/* Avanza los relojes de los canales `cycles` ciclos */
static void clock_channels(int cycles)
{
    for (int n = 0; n < 4; n++) {
        Channel *c = &apu.ch[n];
        c->timer -= cycles;
        while (c->timer <= 0) {
            switch (n) {
            case 0:
            case 1:
                c->timer += (2048 - c->freq) * 4;
                c->step = (c->step + 1) & 7;
                break;
            case 2:
                c->timer += (2048 - c->freq) * 2;
                c->position = (c->position + 1) & 31;
                break;
            default: {
                c->timer += noise_divisor[c->divisor] << c->clock_shift;
                int bit = (c->lfsr ^ (c->lfsr >> 1)) & 1;
                c->lfsr = (u16)((c->lfsr >> 1) | (bit << 14));
                if (c->width7)
                    c->lfsr = (u16)((c->lfsr & ~0x40) | (bit << 6));
                break;
            }
            }
        }
    }
}

#define STEP 4  /* resolución de la simulación, en ciclos */

int apu_render(float *out, int max_frames, u32 cycles)
{
    const double cycles_per_sample = CPU_HZ / APU_SAMPLE_RATE;
    /* Pasa-altos equivalente al capacitor de salida del DMG */
    const float charge = 0.996f;
    int frames = 0;

    for (u32 done = 0; done < cycles; done += STEP) {
        if (apu.power) {
            apu.seq_timer -= STEP;
            if (apu.seq_timer <= 0) {
                apu.seq_timer += 8192;
                sequencer_step();
            }
            clock_channels(STEP);
            for (int n = 0; n < 4; n++)
                apu.sum[n] += channel_output(n) * STEP;
        }
        apu.sum_cycles += STEP;
        apu.sample_acc += STEP;

        if (apu.sample_acc < cycles_per_sample)
            continue;
        apu.sample_acc -= cycles_per_sample;

        /* DAC: 0-15 -> -1..1, luego paneo (NR51) y volumen maestro (NR50) */
        u8 pan = REG(rNR51), vol = REG(rNR50);
        float left = 0, right = 0;
        for (int n = 0; n < 4; n++) {
            float level = (float)(apu.sum[n] / apu.sum_cycles);
            apu.sum[n] = 0;
            if (!apu.ch[n].dac) continue;
            float analog = 1.0f - level / 7.5f;
            if (pan & (0x10 << n)) left += analog;
            if (pan & (0x01 << n)) right += analog;
        }
        apu.sum_cycles = 0;
        left *= (((vol >> 4) & 7) + 1) / 8.0f;
        right *= ((vol & 7) + 1) / 8.0f;

        float l = left - apu.hp_l, r = right - apu.hp_r;
        apu.hp_l = left - l * charge;
        apu.hp_r = right - r * charge;

        if (frames < max_frames) {
            out[frames * 2] = l * 0.15f;
            out[frames * 2 + 1] = r * 0.15f;
            frames++;
        }
    }
    return frames;
}
