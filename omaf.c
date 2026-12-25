/*
 * OMAF (ISO/IEC 23090-2) signalling of a projected omnidirectional video track.
 *
 * GPAC has no OMAF support: it reads the 'resv' sample entry and unwraps it to the
 * original format, but keeps the 'povd' box of the scheme information as unknown
 * data. This file reads that box - projection format, region-wise packing and
 * rotation - with the stereo arrangement of 'stvi', and turns them into the PID
 * properties the compositor draws from:
 *
 * - Projection, as for the YouTube metadata: a plain equirectangular picture needs
 *   nothing else;
 * - OMAFRegions, for everything the projection type alone does not tell. It is a
 *   list of unsigned integers: a header of OMAF_HDR values, then OMAF_REG values
 *   per region.
 *
 *     header  1 (version), projection type (0: equirectangular, 1: cube), size of
 *             the projected picture, size of the packed picture, then yaw, pitch
 *             and roll in degrees as signed 16.16
 *     region  x, y, width, height in the projected picture, the same in the packed
 *             picture, transform type, 1 if the region has guard bands
 *
 * It also tells which tracks to play in the viewport-dependent profiles. There, the
 * sphere is cut into tiles, at several sizes, a track each; other tracks, of type
 * 'hvc2', have only extractors: each builds one picture from the large tiles of one
 * side of the sphere and the small tiles of the rest. They are alternatives, so one
 * is played, the one that is sharpest straight ahead.
 *
 * Of a stereoscopic picture, only the left view is described: the regions are those
 * of the left view, in the coordinates of a monoscopic projected picture.
 */
#include <gpac/internal/isomedia_dev.h>
#include <gpac/filters.h>
#include <gpac/constants.h>
#include "omaf.h"

#define OMAF_HDR	9
#define OMAF_REG	10

enum { OMAF_MONO = 0, OMAF_SIDE_BY_SIDE = 3, OMAF_TOP_BOTTOM = 4 };

/* A box GPAC does not know, among the children of another. Inside 'povd', itself
 * unknown, the children are kept too, with the payload that follows their header. */
static GF_UnknownBox *find_unknown(GF_List *boxes, u32 type)
{
	u32 i, count = gf_list_count(boxes);
	for (i = 0; i < count; i++) {
		GF_UnknownBox *b = gf_list_get(boxes, i);
		if ((b->type == GF_ISOM_BOX_TYPE_UNKNOWN) && (b->original_4cc == type)) return b;
	}
	return NULL;
}

/* 'stvi': schemes 1 (frame packing SEI message) and 4 (ISO/IEC 23091-2) both write
 * the arrangement first, with the same values for the two that OMAF allows here. */
static u32 stereo_arrangement(GF_List *boxes)
{
	GF_StereoVideoBox *stvi = (GF_StereoVideoBox *) gf_isom_box_find_child(boxes, GF_ISOM_BOX_TYPE_STVI);
	if (!stvi || !stvi->sit_len || !stvi->stereo_indication_type) return OMAF_MONO;
	if ((stvi->stereo_scheme != 1) && (stvi->stereo_scheme != 4)) return OMAF_MONO;
	switch (stvi->stereo_indication_type[0]) {
	case OMAF_SIDE_BY_SIDE: return OMAF_SIDE_BY_SIDE;
	case OMAF_TOP_BOTTOM: return OMAF_TOP_BOTTOM;
	}
	return OMAF_MONO;
}

/* RegionWisePackingStruct. Returns the values of OMAFRegions, or NULL if the box is
 * damaged or uses a packing type other than the rectangular one. */
static u32 *read_rwpk(const u8 *data, u32 size, u32 stereo, u32 *nb_vals)
{
	GF_BitStream *bs;
	u32 *vals = NULL;
	u32 i, nb_regions, nb = 0, pw, ph, kw, kh;
	Bool matching;

	if (size < 18) return NULL;
	bs = gf_bs_new(data, size, GF_BITSTREAM_READ);
	if (!bs) return NULL;
	gf_bs_read_u32(bs);		//version and flags
	matching = gf_bs_read_int(bs, 1);
	gf_bs_read_int(bs, 7);
	nb_regions = gf_bs_read_u8(bs);
	pw = gf_bs_read_u32(bs);
	ph = gf_bs_read_u32(bs);
	kw = gf_bs_read_u16(bs);
	kh = gf_bs_read_u16(bs);
	if (stereo == OMAF_SIDE_BY_SIDE) pw /= 2;
	else if (stereo == OMAF_TOP_BOTTOM) ph /= 2;

	if (!nb_regions || !pw || !ph || !kw || !kh || (pw > 0x7FFFFFFF) || (ph > 0x7FFFFFFF)) goto err;
	vals = gf_malloc(sizeof(u32) * (OMAF_HDR + OMAF_REG * nb_regions));
	if (!vals) goto err;
	memset(vals, 0, sizeof(u32) * OMAF_HDR);
	vals[2] = pw;
	vals[3] = ph;
	vals[4] = kw;
	vals[5] = kh;

	for (i = 0; i < nb_regions; i++) {
		u32 *r = &vals[OMAF_HDR + OMAF_REG * nb];
		Bool guard;
		gf_bs_read_int(bs, 3);
		guard = gf_bs_read_int(bs, 1);
		if (gf_bs_read_int(bs, 4)) goto err;
		r[2] = gf_bs_read_u32(bs);
		r[3] = gf_bs_read_u32(bs);
		r[1] = gf_bs_read_u32(bs);
		r[0] = gf_bs_read_u32(bs);
		r[8] = gf_bs_read_int(bs, 3);
		gf_bs_read_int(bs, 5);
		r[6] = gf_bs_read_u16(bs);
		r[7] = gf_bs_read_u16(bs);
		r[5] = gf_bs_read_u16(bs);
		r[4] = gf_bs_read_u16(bs);
		r[9] = guard;
		if (guard) {
			gf_bs_read_u32(bs);		//widths and heights of the bands
			gf_bs_read_u16(bs);		//their types
		}
		if (gf_bs_is_overflow(bs)) goto err;

		//without the matching flag, the regions of both views are listed
		if (stereo && !matching && ((r[0] >= pw) || (r[1] >= ph))) continue;
		//a region may cross the right edge of the projected picture, no other one
		if (!r[2] || !r[3] || (r[0] >= pw) || (r[2] > pw) || (r[1] >= ph) || (r[3] > ph - r[1])) goto err;
		if (!r[6] || !r[7] || (r[4] + r[6] > kw) || (r[5] + r[7] > kh)) goto err;
		nb++;
	}
	if (!nb) goto err;
	gf_bs_del(bs);
	*nb_vals = OMAF_HDR + OMAF_REG * nb;
	return vals;

err:
	gf_bs_del(bs);
	if (vals) gf_free(vals);
	return NULL;
}

/* No 'rwpk': one region, the whole picture or its left view. */
static u32 *whole_picture(GF_ISOFile *mov, u32 track, u32 stsd_idx, u32 stereo, u32 *nb_vals)
{
	u32 w = 0, h = 0, *vals;
	gf_isom_get_visual_info(mov, track, stsd_idx, &w, &h);
	if (!w || !h) return NULL;
	vals = gf_malloc(sizeof(u32) * (OMAF_HDR + OMAF_REG));
	if (!vals) return NULL;
	memset(vals, 0, sizeof(u32) * (OMAF_HDR + OMAF_REG));
	vals[4] = w;
	vals[5] = h;
	if (stereo == OMAF_SIDE_BY_SIDE) w /= 2;
	else if (stereo == OMAF_TOP_BOTTOM) h /= 2;
	vals[2] = vals[OMAF_HDR + 2] = vals[OMAF_HDR + 6] = w;
	vals[3] = vals[OMAF_HDR + 3] = vals[OMAF_HDR + 7] = h;
	*nb_vals = OMAF_HDR + OMAF_REG;
	return vals;
}

static GF_SampleEntryBox *sample_entry(GF_TrackBox *trak, u32 stsd_idx)
{
	if (!trak || !trak->Media || !trak->Media->information || !trak->Media->information->sampleTable
	        || !trak->Media->information->sampleTable->SampleDescription) return NULL;
	return gf_list_get(trak->Media->information->sampleTable->SampleDescription->child_boxes, stsd_idx-1);
}

Bool isor_is_tile_extractor(GF_ISOFile *mov, u32 track)
{
	GF_ProtectionSchemeInfoBox *rinf;
	u32 i, type;
	s32 nb_refs = gf_isom_get_reference_count(mov, track, GF_ISOM_REF_SCAL);
	GF_SampleEntryBox *ent = (nb_refs > 0) ? sample_entry(gf_isom_get_track_box(mov, track), 1) : NULL;
	if (!ent) return GF_FALSE;

	type = ent->type;
	rinf = (GF_ProtectionSchemeInfoBox *) gf_isom_box_find_child(ent->child_boxes, GF_ISOM_BOX_TYPE_RINF);
	if (rinf && rinf->original_format) type = rinf->original_format->data_format;
	if ((type != GF_ISOM_BOX_TYPE_HVC2) && (type != GF_ISOM_BOX_TYPE_HEV2)) return GF_FALSE;
	if (gf_isom_get_hevc_lhvc_type(mov, track, 1) != GF_ISOM_HEVCTYPE_HEVC_ONLY) return GF_FALSE;

	//nothing to build a picture from if the tiles are in other files
	for (i = 0; i < (u32) nb_refs; i++) {
		u32 ref = 0;
		if (gf_isom_get_reference(mov, track, GF_ISOM_REF_SCAL, i+1, &ref) || !ref) return GF_FALSE;
	}
	return GF_TRUE;
}

/* Coded samples per sample of the projected picture, straight ahead: the middle of an
 * equirectangular picture or of the front face of a cube. 0 if unknown. */
static Double sharpness_ahead(GF_ISOFile *mov, u32 track)
{
	GF_SampleEntryBox *ent = sample_entry(gf_isom_get_track_box(mov, track), 1);
	GF_ProtectionSchemeInfoBox *rinf;
	GF_UnknownBox *povd, *prfr, *rwpk;
	Double res = 0;
	u32 i, x, y, nb_vals = 0, *vals;

	rinf = ent ? (GF_ProtectionSchemeInfoBox *) gf_isom_box_find_child(ent->child_boxes, GF_ISOM_BOX_TYPE_RINF) : NULL;
	povd = (rinf && rinf->info) ? find_unknown(rinf->info->child_boxes, GF_4CC('p','o','v','d')) : NULL;
	if (!povd) return 0;
	prfr = find_unknown(povd->child_boxes, GF_4CC('p','r','f','r'));
	rwpk = find_unknown(povd->child_boxes, GF_4CC('r','w','p','k'));
	if (!prfr || (prfr->dataSize < 5) || !rwpk) return 0;
	vals = read_rwpk(rwpk->data, rwpk->dataSize, stereo_arrangement(rinf->info->child_boxes), &nb_vals);
	if (!vals) return 0;
	x = vals[2] / 2;
	y = (prfr->data[4] & 0x1F) ? vals[3] / 4 : vals[3] / 2;
	for (i = OMAF_HDR; i < nb_vals; i += OMAF_REG) {
		u32 *r = &vals[i];
		if ((x < r[0]) || (x - r[0] >= r[2]) || (y < r[1]) || (y - r[1] >= r[3])) continue;
		res = (Double) r[6] * r[7] / r[2] / r[3];
		break;
	}
	gf_free(vals);
	return res;
}

Bool isor_play_with_tiles(GF_ISOFile *mov, u32 track)
{
	u32 i, count = gf_isom_get_track_count(mov);
	GF_ISOTrackID id = gf_isom_get_track_id(mov, track);
	GF_TrackBox *trak = gf_isom_get_track_box(mov, track);
	Double best;

	if (!isor_is_tile_extractor(mov, track)) {
		for (i = 1; i <= count; i++) {
			if (gf_isom_has_track_reference(mov, i, GF_ISOM_REF_SCAL, id) && isor_is_tile_extractor(mov, i))
				return GF_FALSE;
		}
		return GF_TRUE;
	}
	if (!trak->Header || !trak->Header->alternate_group) return GF_TRUE;

	best = sharpness_ahead(mov, track);
	for (i = 1; i <= count; i++) {
		Double other;
		GF_TrackBox *alt = gf_isom_get_track_box(mov, i);
		if ((i == track) || !alt || !alt->Header || (alt->Header->alternate_group != trak->Header->alternate_group)) continue;
		if (!gf_isom_is_track_enabled(mov, i) || !isor_is_tile_extractor(mov, i)) continue;
		other = sharpness_ahead(mov, i);
		if ((other > best) || ((other == best) && (i < track))) return GF_FALSE;
	}
	return GF_TRUE;
}

Bool isor_declare_omaf(GF_ISOFile *mov, u32 track, u32 stsd_idx, GF_FilterPid *pid)
{
	GF_ProtectionSchemeInfoBox *rinf;
	GF_UnknownBox *povd, *prfr, *rwpk, *rotn;
	GF_SampleEntryBox *ent;
	GF_PropertyValue p;
	u32 i, nb_vals = 0, stereo = OMAF_MONO, projection;
	u32 *vals = NULL;

	gf_filter_pid_set_property_str(pid, OMAF_REGIONS, NULL);
	ent = sample_entry(gf_isom_get_track_box(mov, track), stsd_idx);
	if (!ent) return GF_FALSE;

	//the projection and the stereo arrangement share the scheme information
	rinf = (GF_ProtectionSchemeInfoBox *) gf_isom_box_find_child(ent->child_boxes, GF_ISOM_BOX_TYPE_RINF);
	if (!rinf || !rinf->info) return GF_FALSE;
	povd = find_unknown(rinf->info->child_boxes, GF_4CC('p','o','v','d'));
	if (!povd) return GF_FALSE;
	stereo = stereo_arrangement(rinf->info->child_boxes);

	prfr = find_unknown(povd->child_boxes, GF_4CC('p','r','f','r'));
	rwpk = find_unknown(povd->child_boxes, GF_4CC('r','w','p','k'));
	rotn = find_unknown(povd->child_boxes, GF_4CC('r','o','t','n'));
	//after 4 bytes of version and flags
	if (!prfr || (prfr->dataSize < 5)) return GF_FALSE;
	projection = prfr->data[4] & 0x1F;
	if (rotn && (rotn->dataSize < 16)) rotn = NULL;
	if (projection > 1) {
		GF_LOG(GF_LOG_WARNING, GF_LOG_CONTAINER, ("[IsoMedia] OMAF projection type %d of track %d is not supported, drawing the picture flat\n", projection, track));
		return GF_FALSE;
	}

	if (rwpk) {
		vals = read_rwpk(rwpk->data, rwpk->dataSize, stereo, &nb_vals);
		if (!vals) {
			GF_LOG(GF_LOG_WARNING, GF_LOG_CONTAINER, ("[IsoMedia] Invalid OMAF region-wise packing in track %d, drawing the picture flat\n", track));
			return GF_FALSE;
		}
	} else if (projection || rotn || stereo) {
		vals = whole_picture(mov, track, stsd_idx, stereo, &nb_vals);
		if (!vals) return GF_FALSE;
	}

	gf_filter_pid_set_property(pid, GF_PROP_PID_PROJECTION_TYPE, &PROP_UINT(projection ? GF_PROJ360_CUBE_MAP : GF_PROJ360_EQR));
	//values of the property: 1 top and bottom, 2 left and right
	if (stereo)
		gf_filter_pid_set_property(pid, GF_PROP_PID_STEREO_TYPE, &PROP_UINT((stereo == OMAF_TOP_BOTTOM) ? 1 : 2));

	if (vals) {
		vals[0] = 1;
		vals[1] = projection;
		for (i = 0; rotn && (i < 3); i++) {
			const u8 *d = rotn->data + 4 + 4*i;
			vals[6 + i] = GF_4CC(d[0], d[1], d[2], d[3]);
		}
		memset(&p, 0, sizeof(GF_PropertyValue));
		p.type = GF_PROP_UINT_LIST;
		p.value.uint_list.nb_items = nb_vals;
		p.value.uint_list.vals = vals;
		gf_filter_pid_set_property_str(pid, OMAF_REGIONS, &p);
		gf_free(vals);
	}
	return GF_TRUE;
}
