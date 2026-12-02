// TyFMCGFX 1.6.9 - writes the menu sounds (common/ps_sound_synth.h) as WAV; tools/gen_sounds.sh turns them into sounds/*.ogg
#include "ps_sound_synth.h"
#include <stdio.h>
int main(int argc, char** argv)
{
    const char* dir = argc > 1 ? argv[1] : ".";
    for (int s = 0; s < PSSND_COUNT; ++s)
    {
        std::vector<float> x = pssnd::Synth(s);
        char p[512]; snprintf(p, sizeof(p), "%s/%s.wav", dir, pssnd::kNames[s]);
        FILE* f = fopen(p, "wb"); if (!f) return 1;
        const uint32_t n = (uint32_t)x.size(), rate = pssnd::kRate, bytes = n * 2, riff = 36 + bytes, fmt = 16, br = rate * 2;
        const uint16_t pcm = 1, ch = 1, ba = 2, bits = 16;
        fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&fmt, 4, 1, f);
        fwrite(&pcm, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&rate, 4, 1, f); fwrite(&br, 4, 1, f); fwrite(&ba, 2, 1, f); fwrite(&bits, 2, 1, f);
        fwrite("data", 1, 4, f); fwrite(&bytes, 4, 1, f);
        for (float v : x) { int q = (int)(v * 32767.f); q = q > 32767 ? 32767 : (q < -32768 ? -32768 : q); int16_t s16 = (int16_t)q; fwrite(&s16, 2, 1, f); }
        fclose(f); printf("%s %u samples (%.2f s)\n", p, n, n / (float)rate);
    }
    return 0;
}
