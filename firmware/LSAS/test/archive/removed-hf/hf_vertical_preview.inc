/* DISPLAY ONLY / 28.1MHz fixed-feed radial vertical; not forecast input.
 * Base0.3m; fixed 25mm feed/junction wires; four quarter-wave radials.
 * Lossless 1mm-radius wire; soil dielectric13 / 0.005S/m.
 * Two successive refinement checks <=0.10dB, not measured calibration.
 * OpenNEC b85a6aabf8c1e2ec57d5f63d7e2128c6ec315599 */
/* vertical-10m-fixedfeed-soil241.out SHA256 2daa2dd550ad011fa9bd0e54bddfbe76063942ff768fa7100e33a9aa21d52f66 */
/* vertical-10m-fixedfeed-soil481.out SHA256 1535632828f111403a312125aed2d432d8f92395ffb42a934d8774ce15680dbf */
/* vertical-10m-fixedfeed-soil721.out SHA256 3ed5b0cd4fc5a85996a1568ecb3ee2783a88e4356e2dcb1ec36b8c9f9c4c99ba */
static const int16_t hf_preview_vertical_10m_soil[91] = {
    -12000, -1865, -1316, -1014, -813, -666, -552, -462, -389, -328, -276, -233, -196,
    -165, -138, -114, -95, -78, -64, -52, -43, -35, -29, -25, -23, -21,
    -22, -23, -26, -29, -34, -40, -47, -54, -63, -73, -83, -94, -106,
    -119, -133, -147, -163, -178, -195, -213, -231, -250, -270, -290, -311, -333,
    -356, -380, -404, -430, -456, -483, -511, -540, -570, -601, -633, -666, -701,
    -737, -774, -813, -853, -895, -940, -986, -1035, -1086, -1141, -1198, -1260, -1326,
    -1396, -1473, -1557, -1650, -1753, -1870, -2005, -2164, -2358, -2609, -2961, -3563, -12000,
};
/* vertical-10m-fixedfeed-pec241.out SHA256 ef5336eb76c0c498f38e7b4d77901f67f1217fd9039b8627d6b7e2c5a6a4e775 */
/* vertical-10m-fixedfeed-pec481.out SHA256 670b2952a0d81659674fceb200092a42a40e204ed70cfa7d6d5782ea3411e174 */
/* vertical-10m-fixedfeed-pec721.out SHA256 d18975beba3c4b689b65fdd3809a80ea465301500d8ac79f62ec8347b9135c78 */
static const int16_t hf_preview_vertical_10m_pec[91] = {
    493, 493, 492, 491, 490, 487, 485, 482, 478, 474, 469, 464, 459,
    453, 446, 440, 432, 424, 416, 407, 398, 388, 377, 367, 355, 344,
    331, 319, 306, 292, 278, 263, 248, 232, 216, 199, 182, 165, 146,
    128, 109, 89, 69, 48, 26, 5, -18, -41, -65, -89, -114, -139,
    -165, -192, -220, -248, -277, -307, -337, -369, -401, -434, -469, -504, -541,
    -579, -618, -658, -701, -744, -790, -838, -888, -941, -996, -1055, -1118, -1185,
    -1257, -1334, -1419, -1513, -1617, -1734, -1869, -2029, -2223, -2474, -2827, -3429, -12000,
};
