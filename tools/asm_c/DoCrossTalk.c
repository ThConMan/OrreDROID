/* Mix some of each of the left and right aux channels into the other (MusyX reverb crosstalk). */
void DoCrossTalk(s32* a, s32* b, f32 start, f32 end)
{
    s32 i;
    for (i = 0; i < 160; i++) {
        f32 l = (f32)a[i], r = (f32)b[i];
        a[i] = (s32)(l * end + r * start);
        b[i] = (s32)(r * end + l * start);
    }
}
