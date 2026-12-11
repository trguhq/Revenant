/* Revenant Arisen: models described in models.txt, built from basic shapes.
 * Every inventory item has one; the inventory draws them as small turning
 * 3D icons, and the world can set them down at full size.
 * GPL-3.0-or-later; see LICENSE.
 */
#ifndef RV_MODEL_H
#define RV_MODEL_H

#include "rv_mesh.h"

struct Model {
    const char *id;
    Group g;
    V3 bmin, bmax;      /* bounds, in metres */
    float radius;       /* of a sphere about the bounds' centre */
    V3 centre;
    bool built;
};

/* The model with this id, built on first use (a missing id gives a small
 * crate so the game never lacks one). */
Model *model_get(const char *id);

/* Run a model's lines into a builder at its current transform (to bake a
 * model into a larger mesh). Returns false for an unknown id. */
bool model_emit(MB &b, const char *id);

/* Draw a model as an inventory icon in a pixel square (x, y from the top
 * left of a w by h screen), turned by yaw. Call between 2D flushes. */
void model_icon(const char *id, float x, float y, float size, float yaw, int screen_w, int screen_h, float alpha = 1.0f);

void models_free();

#endif
