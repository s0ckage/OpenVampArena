#include <assert.h>
#include "q_shared.h"

typedef struct {
    vec3_t normal, rect[4];
    float st[4][2];
} ovaAdvertisement_t;

#include "../../gamecode/code/cgame/ova_runtime119_brand_uv.inc"

int main(void) {
    const ovaAdvertisement_t diagonal = {
        {1.0f, 0.016f, 0.0f},
        {{0, 0, 64}, {0, 0, 0}, {0, 128, 0}, {0, 128, 64}}
    };
    ovaAdvertisement_t board;
    float ratio;

    board = diagonal;
    assert(OVA_AdvertisementUV(&board, &ratio));
    assert(fabs(ratio - 2.0f) < 0.001f);
    assert(board.normal[0] > 0.999f && fabs(board.normal[1]) < 0.001f);
    assert(board.st[0][0] == 0.0f && board.st[0][1] == 0.0f);
    assert(board.st[2][0] == 1.0f && board.st[2][1] == 1.0f);

    board = diagonal;
    VectorScale(board.normal, -1.0f, board.normal);
    assert(OVA_AdvertisementUV(&board, &ratio));
    assert(board.normal[0] < -0.999f);
    assert(board.st[0][0] == 1.0f && board.st[2][0] == 0.0f);

    board = diagonal;
    board.rect[3][0] = 3.0f;
    assert(!OVA_AdvertisementUV(&board, &ratio));
    board = diagonal;
    VectorSet(board.normal, 0, 1, 0);
    assert(!OVA_AdvertisementUV(&board, &ratio));
    return 0;
}
