#ifndef _R3000A_H_
#define _R3000A_H_

#include "common.h"
#include "geom.h"
#include "level.h"
#include "gool.h"
#include "formats/svtx.h"
#include "formats/tgeo.h"
#include "formats/wgeo.h"
#include "formats/slst.h"
#include "formats/zdat.h"
#include "formats/cvtx.h"

extern void RSlstDecodeForward(slst_item *item, poly_id_list *src, poly_id_list *dst);
extern void RSlstDecodeBackward(slst_item *item, poly_id_list *src, poly_id_list *dst);
extern void RMemcpy(const void *src, void *dst, size_t count);

extern void RGpuResetOT(void *ot, int len);
extern long RIncTickCount(void);

extern uint32_t RSqrMagnitude2(int32_t a, int32_t b);
extern uint32_t RSqrMagnitude3(int32_t a, int32_t b, int32_t c);

extern void RGteTransformSvtx(svtx_frame *frame, void *ot, tgeo_polygon *polys,
  tgeo_header *header, int cull_mask, int far, void **prims_tail,
  const quad28_t *regions, int flag);
extern void RGteTransformCvtx(cvtx_frame *frame, void *ot, tgeo_polygon *polys,
  tgeo_header *header, int cull_mask, int far, void **prims_tail,
  const quad28_t *regions, int shamt);
extern int RGteProjectBound(bound *lbound, vec *col, vec *trans, vec *_cam_trans);

extern void RGteTransformWorlds(poly_id_list *poly_id_list, void *ot, int far,
  int anim_phase, void **prims_tail, const quad28_t *regions);
extern void RGteTransformWorldsFog(poly_id_list *poly_id_list, void *ot, int far,
  int anim_phase, void **prims_tail, const quad28_t *regions);
extern void RGteTransformWorldsRipple(poly_id_list *poly_id_list, void *ot, int far,
  int anim_phase, void **prims_tail, const quad28_t *regions);
extern void RGteTransformWorldsLightning(poly_id_list *poly_id_list, void *ot, int far,
  int anim_phase, void **prims_tail, const quad28_t *regions);
extern void RGteTransformWorldsDark(poly_id_list *poly_id_list, void *ot, int far,
  int anim_phase, void **prims_tail, const quad28_t *regions, int fog, int shamt);
extern void RGteTransformWorldsDark2(poly_id_list *poly_id_list, void *ot, int far,
  int anim_phase, void **prims_tail, const quad28_t *regions);

extern int RZoneQueryOctree(zone_rect *rect, bound *bound,
                            zone_query_results *results, int result_count);
extern int RPlotQueryWalls(zone_query *query, bound *nodes_bound,
                           int flag, int test_y1_t1, int test_y1, int test_y2,
                           int trans_x, int trans_z);
extern void RFindFloorY(gool_object *obj, zone_query *query, 
                        bound *nodes_bound, bound *collider_bound, int32_t max_y, 
                        zone_query_summary *summary, int32_t default_y,
                        int (*func)(gool_object*, uint32_t));
extern int RFindCeilY(gool_object *obj, zone_query *query, 
                      bound *nodes_bound, bound *collider_bound,
                      int type_a, int type_b, int32_t default_y);

extern void RGteCalcObjectMatrices(mat16 *m_rot, tgeo_header *header,
  gool_vectors *vectors, gool_colors *colors);
extern void RGteCalcObjectRotMatrix(mat16 *m_rot, tgeo_header *header,
  gool_vectors *vectors);
extern int RGteCalcSpriteRotMatrix(gool_vectors *vectors, gool_vectors *cam,
  int flag, int shrink, mat16 *m_rot, int depth, int max_depth);
extern void RGteTransformSprite(void *ot, texinfo2 *texinfo, tpageinfo pginfo, 
                                int size, int far, 
                                void **prims_tail, const quad28_t *regions);

typedef struct {
  /*  */
  char reserved[0x40];
  uint32_t consts[2];
  union {
    uint32_t vars[46];
    bound2 obj_extents;
    struct {
      rgb far_color1;
      int far_t1;
      rgb far_color2;
      int far_t2;
    };
    struct {
      rgb dark_illum;
      int dark_shamt_add;
      int dark_shamt_sub;
      int dark_amb_fx0;
      int dark_amb_fx1;
    };
  };
  union {
    struct {
      zone_world worlds[8];
      uint8_t polymem[0x100];
    };
    struct {
      uint32_t wall_bitmap[32];
      uint32_t wall_cache[2*64];
      uint32_t circle_bitmap[32];
    };
  };
} psx_scratch;

extern psx_scratch scratch;

#endif /* _R3000A_H_ */