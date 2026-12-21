#include <dolphin/thp.h>

u32 THPAudioDecode(s16* audioBuffer, u8* audioFrame, s32 flag)
{
	THPAudioRecordHeader* header;
	THPAudioDecodeInfo decInfo;
	u8 *left, *right;
	s16 *decLeftPtr, *decRightPtr;
	s16 yn1, yn2;
	s32 i;
	s32 step;
	s32 sample;
	s64 yn;

	if (audioBuffer == NULL || audioFrame == NULL) {
		return 0;
	}

#ifdef TARGET_PC
	// The record header is big-endian on disc: decode from a host-order copy.
	THPAudioRecordHeader hostHeader;
	{
		const u8* b = audioFrame;
		s16* coef   = &hostHeader.lCoef[0][0];
		int i;
		hostHeader.offsetNextChannel = port_be32(b + 0);
		hostHeader.sampleSize        = port_be32(b + 4);
		for (i = 0; i < 32; i++)
			coef[i] = (s16)port_be16(b + 8 + i * 2); // lCoef then rCoef
		hostHeader.lYn1 = (s16)port_be16(b + 0x48);
		hostHeader.lYn2 = (s16)port_be16(b + 0x4A);
		hostHeader.rYn1 = (s16)port_be16(b + 0x4C);
		hostHeader.rYn2 = (s16)port_be16(b + 0x4E);
	}
	header = &hostHeader;
#else
	header = (THPAudioRecordHeader*)audioFrame;
#endif
	left   = audioFrame + sizeof(THPAudioRecordHeader);
	right  = left + header->offsetNextChannel;

	if (flag == 1) {
		decRightPtr = audioBuffer;
		decLeftPtr  = audioBuffer + header->sampleSize;
		step        = 1;
	} else {
		decRightPtr = audioBuffer;
		decLeftPtr  = audioBuffer + 1;
		step        = 2;
	}

	if (header->offsetNextChannel == 0) {
		__THPAudioInitialize(&decInfo, left);

		yn1 = header->lYn1;
		yn2 = header->lYn2;

		for (i = 0; i < header->sampleSize; i++) {
			sample = __THPAudioGetNewSample(&decInfo);
			yn     = header->lCoef[decInfo.predictor][1] * yn2;
			yn += header->lCoef[decInfo.predictor][0] * yn1;
			yn += (sample << decInfo.scale) << 11;
			yn <<= 5;

			if ((u16)(yn & 0xffff) > 0x8000) {
				yn += 0x10000;
			} else if ((u16)(yn & 0xffff) == 0x8000) {
				if ((yn & 0x10000))
					yn += 0x10000;
			}

			if (yn > 2147483647LL) {
				yn = 2147483647LL;
			}

			if (yn < -2147483648LL) {
				yn = -2147483648LL;
			}

			*decLeftPtr = (s16)(yn >> 16);
			decLeftPtr += step;
			*decRightPtr = (s16)(yn >> 16);
			decRightPtr += step;
			yn2 = yn1;
			yn1 = (s16)(yn >> 16);
		}
	} else {
		__THPAudioInitialize(&decInfo, left);

		yn1 = header->lYn1;
		yn2 = header->lYn2;

		for (i = 0; i < header->sampleSize; i++) {
			sample = __THPAudioGetNewSample(&decInfo);
			yn     = header->lCoef[decInfo.predictor][1] * yn2;
			yn += header->lCoef[decInfo.predictor][0] * yn1;
			yn += (sample << decInfo.scale) << 11;
			yn <<= 5;
			if ((u16)(yn & 0xffff) > 0x8000) {
				yn += 0x10000;
			} else {
				if ((u16)(yn & 0xffff) == 0x8000) {
					if ((yn & 0x10000))
						yn += 0x10000;
				}
			}

			if (yn > 2147483647LL) {
				yn = 2147483647LL;
			}

			if (yn < -2147483648LL) {
				yn = -2147483648LL;
			}

			*decLeftPtr = (s16)(yn >> 16);
			decLeftPtr += step;
			yn2 = yn1;
			yn1 = (s16)(yn >> 16);
		}

		__THPAudioInitialize(&decInfo, right);

		yn1 = header->rYn1;
		yn2 = header->rYn2;

		for (i = 0; i < header->sampleSize; i++) {
			sample = __THPAudioGetNewSample(&decInfo);
			yn     = header->rCoef[decInfo.predictor][1] * yn2;
			yn += header->rCoef[decInfo.predictor][0] * yn1;
			yn += (sample << decInfo.scale) << 11;
			yn <<= 5;

			if ((u16)(yn & 0xffff) > 0x8000) {
				yn += 0x10000;
			} else {
				if ((u16)(yn & 0xffff) == 0x8000) {
					if ((yn & 0x10000))
						yn += 0x10000;
				}
			}

			if (yn > 2147483647LL) {
				yn = 2147483647LL;
			}

			if (yn < -2147483648LL) {
				yn = -2147483648LL;
			}

			*decRightPtr = (s16)(yn >> 16);
			decRightPtr += step;
			yn2 = yn1;
			yn1 = (s16)(yn >> 16);
		}
	}

	return header->sampleSize;
}

static s32 __THPAudioGetNewSample(THPAudioDecodeInfo* info)
{
	s32 sample;

	if (!(info->offsetNibbles & 0x0f)) {
		info->predictor = (u8)((*(info->encodeData) & 0x70) >> 4);
		info->scale     = (u8)((*(info->encodeData) & 0xF));
		info->encodeData++;
		info->offsetNibbles += 2;
	}

	if (info->offsetNibbles & 0x1) {
		sample = (s32)((*(info->encodeData) & 0xF) << 28) >> 28;
		info->encodeData++;
	} else {
		sample = (s32)((*(info->encodeData) & 0xF0) << 24) >> 28;
	}

	info->offsetNibbles++;
	return sample;
}

static void __THPAudioInitialize(THPAudioDecodeInfo* info, u8* ptr)
{
	info->encodeData    = ptr;
	info->offsetNibbles = 2;
	info->predictor     = (u8)((*(info->encodeData) & 0x70) >> 4);
	info->scale         = (u8)((*(info->encodeData) & 0xF));
	info->encodeData++;
}
