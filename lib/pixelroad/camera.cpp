#include "camera.h"

#include <cmath>

namespace pixelroad {

void Camera::centrer(const Voiture& v) {
  dx_ = dy_ = 0;
  secousse_ = 0;
  x_ = v.x;
  y_ = v.y;
}

void Camera::suivre(const Voiture& v, float dt) {
  // Décalage visé : dans le sens de la vitesse, borné
  float vx = v.vx * AVANCE_CAMERA_S, vy = v.vy * AVANCE_CAMERA_S;
  const float n = sqrtf(vx * vx + vy * vy);
  if (n > AVANCE_MAX) {
    vx *= AVANCE_MAX / n;
    vy *= AVANCE_MAX / n;
  }
  const float k = SUIVI_CAMERA * dt < 1 ? SUIVI_CAMERA * dt : 1;
  dx_ += (vx - dx_) * k;
  dy_ += (vy - dy_) * k;
  x_ = v.x + dx_;
  y_ = v.y + dy_;
  // Secousse : déplacement au hasard, de plus en plus petit
  if (secousse_ > 0) {
    secousse_ -= dt;
    if (secousse_ < 0) secousse_ = 0;
    pas_ -= dt;
    if (pas_ <= 0) {  // direction au hasard, gardée SECOUSSE_PAS_S (moins nerveux)
      pas_ += SECOUSSE_PAS_S;
      if (pas_ <= 0) pas_ = SECOUSSE_PAS_S;
      hasard_ = hasard_ * 1664525u + 1013904223u;
      const float a = (hasard_ >> 8) * (6.2831853f / 16777216.0f);
      sx_ = cosf(a);
      sy_ = sinf(a);
    }
    const float amplitude = SECOUSSE_PX * secousse_ / SECOUSSE_S;
    x_ += amplitude * sx_;
    y_ += amplitude * sy_;
  }
}

}  // namespace pixelroad
