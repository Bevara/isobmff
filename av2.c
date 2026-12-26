/*
 * AV2 tracks: AV2 Codec ISO Media File Format Binding, see av2.h
 */
#include "av2.h"

GF_Box *av2c_box_new()
{
	ISOM_DECL_BOX_ALLOC(AV2ConfigurationBox, AV2_BOX_TYPE_AV2C);
	return (GF_Box *)tmp;
}

void av2c_box_del(GF_Box *s)
{
	AV2ConfigurationBox *ptr = (AV2ConfigurationBox *)s;
	if (ptr->data) gf_free(ptr->data);
	gf_free(ptr);
}

GF_Err av2c_box_read(GF_Box *s, GF_BitStream *bs)
{
	AV2ConfigurationBox *ptr = (AV2ConfigurationBox *)s;

	/*255 units at most, and none of them is a picture*/
	if (!ptr->size || (ptr->size > 0x1000000)) return GF_ISOM_INVALID_FILE;
	if (ptr->data) gf_free(ptr->data);
	ptr->data_size = (u32)ptr->size;
	ptr->data = gf_malloc(ptr->data_size);
	if (!ptr->data) return GF_OUT_OF_MEM;
	if (gf_bs_read_data(bs, ptr->data, ptr->data_size) != ptr->data_size) return GF_ISOM_INVALID_FILE;
	ptr->size = 0;
	return GF_OK;
}

#ifndef GPAC_DISABLE_ISOM_WRITE
GF_Err av2c_box_write(GF_Box *s, GF_BitStream *bs)
{
	AV2ConfigurationBox *ptr = (AV2ConfigurationBox *)s;
	GF_Err e = gf_isom_box_write_header(s, bs);
	if (e) return e;
	gf_bs_write_data(bs, ptr->data, ptr->data_size);
	return GF_OK;
}

GF_Err av2c_box_size(GF_Box *s)
{
	s->size += ((AV2ConfigurationBox *)s)->data_size;
	return GF_OK;
}
#endif

/*the units of av2C must fill the box: number of units minus one, then each one
after its size in leb128*/
static Bool av2c_is_valid(const u8 *data, u32 size)
{
	u32 i, pos = 2, count;
	if (size < 2) return GF_FALSE;
	count = 1 + data[1];

	while (count--) {
		u64 obu_size = 0;
		for (i = 0; ; i++) {
			if ((i == 8) || (pos >= size)) return GF_FALSE;
			obu_size |= ((u64)(data[pos] & 0x7f)) << (7 * i);
			if (!(data[pos++] & 0x80)) break;
		}
		if (!obu_size || (obu_size > size - pos)) return GF_FALSE;
		pos += (u32)obu_size;
	}
	return GF_TRUE;
}

GF_Err av2_get_config(GF_ISOFile *file, u32 track, u32 stsd_idx, u8 **dsi, u32 *dsi_size)
{
	AV2ConfigurationBox *cfg;
	GF_SampleEntryBox *entry;
	GF_TrackBox *trak = gf_isom_get_track_box(file, track);

	*dsi = NULL;
	*dsi_size = 0;
	if (!trak || !trak->Media || !stsd_idx) return GF_BAD_PARAM;
	entry = gf_list_get(trak->Media->information->sampleTable->SampleDescription->child_boxes, stsd_idx - 1);
	if (!entry) return GF_BAD_PARAM;

	cfg = (AV2ConfigurationBox *)gf_isom_box_find_child(entry->child_boxes, AV2_BOX_TYPE_AV2C);
	if (!cfg)
		cfg = (AV2ConfigurationBox *)gf_isom_box_find_child(entry->child_boxes, AV2_BOX_TYPE_AU2C);
	if (!cfg || !cfg->data) {
		GF_LOG(GF_LOG_ERROR, GF_LOG_CONTAINER, ("[AV2] Track %d has no configuration box\n", track));
		return GF_ISOM_INVALID_FILE;
	}
	if (cfg->data[0] >> 4) {
		GF_LOG(GF_LOG_ERROR, GF_LOG_CONTAINER, ("[AV2] Track %d: version %d of the configuration box is unknown\n", track, cfg->data[0] >> 4));
		return GF_NOT_SUPPORTED;
	}
	if (cfg->type == AV2_BOX_TYPE_AU2C) return GF_OK;

	if (!av2c_is_valid(cfg->data, cfg->data_size)) {
		GF_LOG(GF_LOG_ERROR, GF_LOG_CONTAINER, ("[AV2] Track %d: invalid configuration box\n", track));
		return GF_ISOM_INVALID_FILE;
	}
	*dsi = gf_malloc(cfg->data_size);
	if (!*dsi) return GF_OUT_OF_MEM;
	memcpy(*dsi, cfg->data, cfg->data_size);
	*dsi_size = cfg->data_size;
	return GF_OK;
}
