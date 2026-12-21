/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The three welded skirt controls in the matching Defensive clip. */
static const short angelyssContactKeys[2][24][3][3] = {
    {
        {{-236, -243, 1432}, {-244, -342, 1450}, {-254, -278, 1387}},
        {{-240, -249, 1426}, {-250, -347, 1442}, {-259, -281, 1382}},
        {{-248, -262, 1410}, {-261, -358, 1422}, {-268, -288, 1368}},
        {{-254, -278, 1390}, {-272, -369, 1396}, {-272, -294, 1348}},
        {{-253, -290, 1373}, {-276, -372, 1373}, {-264, -295, 1333}},
        {{-249, -296, 1368}, {-275, -371, 1366}, {-255, -293, 1331}},
        {{-243, -303, 1367}, {-271, -371, 1363}, {-245, -295, 1334}},
        {{-230, -323, 1365}, {-261, -376, 1365}, {-224, -305, 1347}},
        {{-219, -352, 1361}, {-250, -393, 1373}, {-206, -333, 1367}},
        {{-216, -366, 1356}, {-247, -405, 1374}, {-201, -350, 1372}},
        {{-216, -364, 1357}, {-247, -404, 1375}, {-201, -349, 1373}},
        {{-215, -361, 1360}, {-247, -401, 1378}, {-201, -345, 1375}},
        {{-215, -356, 1364}, {-246, -396, 1382}, {-201, -338, 1377}},
        {{-213, -350, 1368}, {-245, -390, 1386}, {-200, -331, 1379}},
        {{-212, -343, 1373}, {-244, -384, 1391}, {-198, -324, 1380}},
        {{-211, -338, 1377}, {-242, -378, 1395}, {-196, -318, 1381}},
        {{-209, -333, 1380}, {-240, -372, 1398}, {-194, -313, 1382}},
        {{-208, -330, 1382}, {-239, -368, 1400}, {-191, -309, 1382}},
        {{-208, -329, 1383}, {-238, -367, 1401}, {-190, -308, 1382}},
        {{-223, -303, 1382}, {-250, -359, 1378}, {-214, -289, 1351}},
        {{-246, -283, 1389}, {-264, -372, 1392}, {-260, -296, 1346}},
        {{-245, -266, 1411}, {-258, -361, 1422}, {-265, -290, 1369}},
        {{-239, -250, 1426}, {-249, -348, 1442}, {-258, -281, 1383}},
        {{-236, -243, 1432}, {-244, -342, 1450}, {-254, -278, 1387}},
    },
    {
        {{-222, -265, 1436}, {-226, -364, 1455}, {-239, -301, 1391}},
        {{-226, -271, 1430}, {-231, -369, 1447}, {-244, -304, 1386}},
        {{-234, -285, 1415}, {-243, -382, 1428}, {-253, -312, 1372}},
        {{-241, -302, 1395}, {-253, -394, 1402}, {-258, -320, 1353}},
        {{-241, -314, 1378}, {-258, -399, 1378}, {-252, -322, 1337}},
        {{-238, -320, 1373}, {-258, -398, 1370}, {-245, -320, 1334}},
        {{-233, -326, 1371}, {-255, -399, 1366}, {-237, -321, 1334}},
        {{-219, -344, 1370}, {-246, -401, 1365}, {-216, -327, 1346}},
        {{-208, -369, 1367}, {-237, -414, 1371}, {-199, -348, 1364}},
        {{-203, -383, 1363}, {-233, -424, 1374}, {-192, -364, 1371}},
        {{-203, -382, 1364}, {-233, -423, 1375}, {-192, -362, 1372}},
        {{-203, -378, 1367}, {-232, -420, 1378}, {-191, -358, 1373}},
        {{-202, -373, 1370}, {-232, -415, 1382}, {-191, -353, 1375}},
        {{-202, -366, 1374}, {-231, -409, 1385}, {-192, -345, 1375}},
        {{-201, -359, 1378}, {-231, -403, 1388}, {-191, -338, 1375}},
        {{-201, -353, 1382}, {-230, -397, 1390}, {-190, -331, 1375}},
        {{-200, -348, 1385}, {-229, -392, 1393}, {-189, -327, 1375}},
        {{-200, -345, 1387}, {-228, -388, 1394}, {-187, -323, 1375}},
        {{-199, -343, 1388}, {-227, -387, 1395}, {-186, -322, 1376}},
        {{-215, -322, 1383}, {-237, -388, 1377}, {-211, -314, 1346}},
        {{-233, -307, 1394}, {-246, -397, 1397}, {-247, -322, 1350}},
        {{-231, -288, 1416}, {-240, -384, 1428}, {-250, -314, 1373}},
        {{-225, -272, 1431}, {-231, -370, 1448}, {-243, -305, 1387}},
        {{-222, -265, 1436}, {-226, -364, 1455}, {-239, -301, 1391}},
    },
};
static const float angelyssContactBase[3][3] = {{0.611588124f, -0.596978205f, 0.191434533f}, {-0.520498734f, -0.118340701f, 0.03849562f}, {-0.420250806f, 0.167524209f, -0.789191626f}};
static const float angelyssContactFold[3][3] = {{0.188575987f, -0.235713235f, 0.164974067f}, {-0.24651908f, 0.240102979f, -0.0822397049f}, {-0.243644129f, 0.224643983f, -0.217387246f}};
static const float angelyssContactTransition[3][3][3] = {{{0.0422685985f, 0.104672435f, -0.000690125543f}, {0.0205581989f, -0.179232809f, 0.00867326796f}, {-0.0884974112f, 0.0789791728f, 0.0120272347f}},
    {{0.0751228748f, 0.12296478f, -0.0762915051f}, {0.0107119898f, -0.145208175f, -0.00660881404f}, {-0.0949806918f, 0.0238152597f, 0.090012865f}},
    {{-0.0448427406f, 0.105281331f, 0.0280751625f}, {0.0393357539f, -0.164556278f, 0.0234677486f}, {-0.0222692218f, 0.0640725466f, -0.0297714f}}};
static const float angelyssContactBoundaryNormal[3] = {-0.0132251125f, -0.0103975041f, -0.0646753156f};

static ID_INLINE float R_AngelyssSquare(float value) {
    return value * value;
}

static ID_INLINE void R_AngelyssFaceNormal(vec3_t points[3], vec3_t normal) {
    vec3_t first, second;
    VectorSubtract(points[1], points[0], first);
    VectorSubtract(points[2], points[0], second);
    CrossProduct(first, second, normal);
}

/* Bend around the collapsing interior blend while keeping the seam's
 * surviving edge aligned with its neighbouring faces. */
static void R_AngelyssContactShift(float gait, float phase, vec3_t shifts[3]) {
    const unsigned key = MIN(22u, (unsigned)phase);
    const float blend = phase - key;
    float area, envelope, broad, fold, taper, relative, weights[3], edgeSize, position;
    vec3_t target[3], neutral[3], candidate[3], aim, reference, edge, normalOffset;
    unsigned point, axis;

    for (point = 0; point < 3; ++point) {
        for (axis = 0; axis < 3; ++axis) {
            const short start = angelyssContactKeys[0][key][point][axis];
            const short end = angelyssContactKeys[1][key][point][axis];
            const float a = start + blend * (angelyssContactKeys[0][key + 1][point][axis] - start);
            const float b = end + blend * (angelyssContactKeys[1][key + 1][point][axis] - end);
            const float restA = angelyssContactKeys[0][0][point][axis];
            const float restB = angelyssContactKeys[1][0][point][axis];
            target[point][axis] = (a + gait * (b - a)) * MD3_XYZ_SCALE;
            neutral[point][axis] = (restA + gait * (restB - restA)) * MD3_XYZ_SCALE;
        }
    }
    R_AngelyssFaceNormal(target, aim);
    R_AngelyssFaceNormal(neutral, reference);
    area = VectorLength(aim) / MAX(0.03125f, VectorLength(reference));
    envelope = 4.0f * gait * (1.0f - gait) * expf(-R_AngelyssSquare((phase - 16.4f) / 2.7f));
    broad = envelope * expf(-R_AngelyssSquare(area / 0.199966100f));
    fold = envelope * expf(-R_AngelyssSquare((gait - 0.00520833333f) / 0.0675460596f) -
        R_AngelyssSquare((phase - 18.171875f) / 0.554100306f));
    taper = gait / (gait + 0.004f);
    relative = phase - 18.16f;
    weights[0] = taper * expf(-R_AngelyssSquare(gait / 0.10f) - R_AngelyssSquare(relative / 0.55f));
    weights[1] = taper * expf(-R_AngelyssSquare(gait / 0.035f) - R_AngelyssSquare((relative + 0.11f) / 0.28f));
    weights[2] = taper * expf(-R_AngelyssSquare(gait / 0.055f) - R_AngelyssSquare((relative - 0.14f) / 0.35f));
    for (point = 0; point < 3; ++point) {
        for (axis = 0; axis < 3; ++axis) {
            candidate[point][axis] = target[point][axis] + broad * angelyssContactBase[point][axis] +
                fold * angelyssContactFold[point][axis] + weights[0] * angelyssContactTransition[0][point][axis] +
                weights[1] * angelyssContactTransition[1][point][axis] + weights[2] * angelyssContactTransition[2][point][axis];
        }
    }
    if (phase > 18.0f && phase < 19.0f) {
        const float inside = phase - 18.0f;
        const float weight = 4.0f * inside * (1.0f - inside) *
            expf(-R_AngelyssSquare(gait / 0.01f) - R_AngelyssSquare((phase - 18.15625f) / 0.155f));
        VectorSubtract(candidate[1], candidate[0], edge);
        CrossProduct(angelyssContactBoundaryNormal, edge, normalOffset);
        VectorScale(normalOffset, weight / MAX(DotProduct(edge, edge), 1.0e-6f), normalOffset);
        VectorMA(candidate[0], -1.0f / 3.0f, normalOffset, candidate[0]);
        VectorMA(candidate[1], -1.0f / 3.0f, normalOffset, candidate[1]);
        VectorMA(candidate[2], 2.0f / 3.0f, normalOffset, candidate[2]);
    }
    for (point = 1; point < 3; ++point) {
        for (axis = 0; axis < 3; ++axis) {
            shifts[point][axis] = 0.75f * target[point][axis] + 0.25f * candidate[point][axis];
        }
    }
    VectorSubtract(shifts[2], shifts[1], edge);
    VectorSubtract(target[0], target[1], reference);
    R_AngelyssFaceNormal(candidate, aim);
    CrossProduct(aim, edge, normalOffset);
    edgeSize = MAX(DotProduct(edge, edge), 1.0e-6f);
    position = DotProduct(reference, edge);
    for (axis = 0; axis < 3; ++axis) {
        float center;
        shifts[0][axis] = shifts[1][axis] + (normalOffset[axis] + position * edge[axis]) / edgeSize;
        center = 0.11f * (target[0][axis] + target[1][axis] + target[2][axis] -
            shifts[0][axis] - shifts[1][axis] - shifts[2][axis]);
        for (point = 0; point < 3; ++point) {
            shifts[point][axis] += center - target[point][axis];
        }
    }
}
