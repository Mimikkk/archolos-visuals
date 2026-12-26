#pragma once
#include "Engine.h"
#include <d3d9.h>
namespace ENGINE {
  // for tests, with ZVISUALS_PROFILE=1: how long the parts of a picture take, for the processor and for the graphics card.
  // Everything since the mark before counts for this one
  bool Profile_On();
  void Profile_Start(IDirect3DDevice9* device);
  void Profile_Mark(const char* name);
  // drops what belongs to the device
  void Profile_Drop();
}
