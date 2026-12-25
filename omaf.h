#ifndef _BEVARA_OMAF_H_
#define _BEVARA_OMAF_H_

#include <gpac/isomedia.h>
#include <gpac/filters.h>

/* The compositor reads this property under the same name. */
#define OMAF_REGIONS	"OMAFRegions"

/* Sets the 360 properties of the PID from the OMAF boxes of a sample entry; see omaf.c.
 * Returns GF_FALSE, leaving the PID without them, if there are none that apply. */
Bool isor_declare_omaf(GF_ISOFile *mov, u32 track, u32 stsd_idx, GF_FilterPid *pid);

/* An HEVC track that holds no picture of its own: its extractors build one from the
 * tiles of the tracks it refers to. */
Bool isor_is_tile_extractor(GF_ISOFile *mov, u32 track);

/* In a file with such tracks, GF_FALSE for those that are not to be played: the tiles,
 * and all the tile extractors of an alternate group but one. */
Bool isor_play_with_tiles(GF_ISOFile *mov, u32 track);

#endif
