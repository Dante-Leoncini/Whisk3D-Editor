#include <arm_neon.h>

// Las matrices son column-major. Cada vector NEON calcula las cuatro filas
// de una columna del resultado, en el mismo orden que Matrix4::operator*.
void W3dMultiplyMatrix4Neon(const float* a, const float* b, float* result) {
    const float32x4_t a0 = vld1q_f32(a);
    const float32x4_t a1 = vld1q_f32(a + 4);
    const float32x4_t a2 = vld1q_f32(a + 8);
    const float32x4_t a3 = vld1q_f32(a + 12);

    for (int col = 0; col < 4; ++col) {
        const float* c = b + col * 4;
        float32x4_t r = vmulq_n_f32(a0, c[0]);
        r = vmlaq_n_f32(r, a1, c[1]);
        r = vmlaq_n_f32(r, a2, c[2]);
        r = vmlaq_n_f32(r, a3, c[3]);
        vst1q_f32(result + col * 4, r);
    }
}
