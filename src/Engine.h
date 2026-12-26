// The mod is built once for each engine: Gothic I (1.08k_mod) and Gothic II Night of the Raven (2.6). Both have the same parts at
// other addresses, so every address is written down as At(Gothic I, Gothic II), and 0 means that this engine does not have it.
#pragma once

#if defined(__G1)
#define ENGINE Gothic_I_Classic
#define ENGINE_VERSION Engine_G1
#else
#define ENGINE Gothic_II_Addon
#define ENGINE_VERSION Engine_G2A
#endif

constexpr unsigned At(unsigned gothic1, unsigned gothic2) {
#if defined(__G1)
  (void)gothic2;
  return gothic1;
#else
  (void)gothic1;
  return gothic2;
#endif
}
