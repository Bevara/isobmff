#ifndef _BEVARA_OMAF_H_
#define _BEVARA_OMAF_H_

#include <gpac/isomedia.h>
#include <gpac/filters.h>

/* The compositor reads this property under the same name. */
#define OMAF_REGIONS	"OMAFRegions"

/* Sets the 360 properties of the PID from the OMAF boxes of a sample entry; see omaf.c.
 * Returns GF_FALSE, leaving the PID without them, if there are none that apply. */
Bool isor_declare_omaf(GF_ISOFile *mov, u32 track, u32 stsd_idx, GF_FilterPid *pid);

#endif
