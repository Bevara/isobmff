/*
 * AV2 tracks: AV2 Codec ISO Media File Format Binding, Alliance for Open Media
 * https://aomediacodec.github.io/av2-isobmff/
 *
 * Not in GPAC, which has no codec identifier for AV2 either. AV2_CODECID is
 * shared by value with the decoder (libdav2d/dec_av2.c).
 */
#ifndef BEVARA_AV2_H
#define BEVARA_AV2_H

#include <gpac/internal/isomedia_dev.h>

#define AV2_CODECID		GF_4CC('A','V','2',' ')

enum
{
	/*sequence headers and the like in the sample entry only*/
	AV2_BOX_TYPE_AV02 = GF_4CC('a','v','0','2'),
	AV2_BOX_TYPE_AV2C = GF_4CC('a','v','2','C'),
	/*the same in the samples*/
	AV2_BOX_TYPE_AU02 = GF_4CC('a','u','0','2'),
	AV2_BOX_TYPE_AU2C = GF_4CC('a','u','2','C'),
};

/*av2C and au2C: the bytes of the box, from its VERSION field*/
typedef struct
{
	GF_ISOM_BOX
	u8 *data;
	u32 data_size;
} AV2ConfigurationBox;

/*checks the configuration of a track, and gives what the decoder needs from it:
a copy of av2C for av02, nothing for au02, whose samples hold everything.
Returns an error if the entry is one that the specification says to reject*/
GF_Err av2_get_config(GF_ISOFile *file, u32 track, u32 stsd_idx, u8 **dsi, u32 *dsi_size);

#endif
