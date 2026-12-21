/* MusyX's high-quality reverb for one channel of a 160-sample aux block: pre-delay, three
   comb filters, three all-pass filters, a low-pass, then wet/dry. In C after the decomp's
   own C reading of the asm (musyx_range_80157280.c), on this unit's SND_AUX_REVERBHI. */
void HandleReverb(s32* samples, SND_AUX_REVERBHI* rev, s32 channel)
{
    _SND_REVHI_WORK* w = &rev->rv;
    _SND_REVHI_DELAYLINE* comb = &w->C[channel * 3];
    _SND_REVHI_DELAYLINE* ap = &w->AP[channel * 3];
    f32 wet = w->level * 0.6f, dry = 0.6f - wet;
    f32* pre = w->preDelayLine[channel];
    f32* cur = w->preDelayPtr[channel];
    f32 lp = w->lpLastout[channel];
    s32 i, k;
    for (i = 0; i < 160; i++) {
        f32 in = (f32)samples[i], d = in, mixed = 0.f;
        if (w->preDelayTime != 0) {
            f32* end = pre + w->preDelayTime - 1;
            d = *cur; *cur = in; cur++;
            if (cur == end) cur = pre;
        }
        for (k = 0; k < 3; k++) {
            _SND_REVHI_DELAYLINE* l = &comb[k];
            f32 v = w->combCoef[channel * 3 + k] * l->lastOutput + d;
            *(f32*)((u8*)l->inputs + l->inPoint) = v;
            l->lastOutput = *(f32*)((u8*)l->inputs + l->outPoint);
            l->inPoint += 4; if (l->inPoint == l->length) l->inPoint = 0;
            l->outPoint += 4; if (l->outPoint == l->length) l->outPoint = 0;
            mixed += l->lastOutput;
        }
        for (k = 0; k < 3; k++) {
            _SND_REVHI_DELAYLINE* l = &ap[k];
            f32 v = w->allPassCoeff * l->lastOutput + mixed, prev;
            *(f32*)((u8*)l->inputs + l->inPoint) = v;
            prev = *(f32*)((u8*)l->inputs + l->outPoint);
            l->lastOutput = prev;
            l->inPoint += 4; if (l->inPoint == l->length) l->inPoint = 0;
            l->outPoint += 4; if (l->outPoint == l->length) l->outPoint = 0;
            mixed = prev - w->allPassCoeff * v;
        }
        lp = mixed * 0.3f + w->damping * lp;
        samples[i] = (s32)(wet * lp + dry * in);
    }
    w->lpLastout[channel] = lp;
    w->preDelayPtr[channel] = cur;
}
