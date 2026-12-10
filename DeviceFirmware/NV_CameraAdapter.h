#pragma once

#include "esp_camera.h"

namespace nv {

struct CameraInitResult {
  const char *reason;
  esp_err_t error;
  bool ok;
};

CameraInitResult initializeCamera();

}  // namespace nv
