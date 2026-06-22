#include "mesh_3d.h"

static void render_cube(sr_backbuffer_t* backbuffer, const camera_t* camera, const light_t* light, const material_t* material, sr_fixed_t sina, sr_fixed_t cosa)
{
    static const sr_fixed_t positions[] PROGMEM = {
        -SR_FIXED_1, -SR_FIXED_1, -SR_FIXED_1,
        -SR_FIXED_1,  SR_FIXED_1, -SR_FIXED_1,
         SR_FIXED_1,  SR_FIXED_1, -SR_FIXED_1,
         SR_FIXED_1, -SR_FIXED_1, -SR_FIXED_1,
        -SR_FIXED_1, -SR_FIXED_1,  SR_FIXED_1,
        -SR_FIXED_1,  SR_FIXED_1,  SR_FIXED_1,
         SR_FIXED_1,  SR_FIXED_1,  SR_FIXED_1,
         SR_FIXED_1, -SR_FIXED_1,  SR_FIXED_1,
    };
    static const sr_fixed_t normals[] PROGMEM = {
                  0,           0, -SR_FIXED_1,
                  0,           0,  SR_FIXED_1,
                  0, -SR_FIXED_1,           0,
                  0,  SR_FIXED_1,           0,
        -SR_FIXED_1,           0,           0,
         SR_FIXED_1,           0,           0,
    };
    static const int16_t texcoords0[] PROGMEM = {
              0,      0,
         0x7fff,      0,
              0, 0x7fff,
         0x7fff, 0x7fff,
    };
    static const uint8_t colors[] PROGMEM = {
         255, 255, 255, 255,
         255, 255, 255, 255,
           0,   0,   0, 255,
           0,   0,   0, 255,
    };
    static const vertex_t strips[] PROGMEM = {
        { 1, 0, 3, 3 }, { 2, 0, 2, 2 }, { 0, 0, 1, 1 }, { 3, 0, 0, 0 },
        { 6, 1, 3, 3 }, { 5, 1, 2, 2 }, { 7, 1, 1, 1 }, { 4, 1, 0, 0 },
        { 3, 2, 3, 3 }, { 7, 2, 2, 2 }, { 0, 2, 1, 1 }, { 4, 2, 0, 0 },
        { 1, 3, 3, 3 }, { 5, 3, 2, 2 }, { 2, 3, 1, 1 }, { 6, 3, 0, 0 },
        { 5, 4, 3, 3 }, { 1, 4, 2, 2 }, { 4, 4, 1, 1 }, { 0, 4, 0, 0 },
        { 2, 5, 3, 3 }, { 6, 5, 2, 2 }, { 3, 5, 1, 1 }, { 7, 5, 0, 0 },
    };
    static const uint16_t strip_lengths[] PROGMEM = {
        4,
        4,
        4,
        4,
        4,
        4,
    };
    static const mesh_t cube PROGMEM = {
        positions, sizeof(positions) / sizeof(positions[0]),
        normals, sizeof(normals) / sizeof(normals[0]),
        texcoords0, sizeof(texcoords0) / sizeof(texcoords0[0]),
        colors, sizeof(colors) / sizeof(colors[0]),
        strips, sizeof(strips) / sizeof(strips[0]),
        strip_lengths, sizeof(strip_lengths) / sizeof(strip_lengths[0]),
    };
    render_mesh(backbuffer, camera, light, material, &cube, sina, cosa);
}

static void render_buckyball(sr_backbuffer_t* backbuffer, const camera_t* camera, const light_t* light, const material_t* material, sr_fixed_t sina, sr_fixed_t cosa)
{
    static const sr_fixed_t positions[] PROGMEM = {
        SR_FLOAT_TO_FIXED( 0.3540400), SR_FLOAT_TO_FIXED( 0.000000), SR_FLOAT_TO_FIXED( 0.956759),
        SR_FLOAT_TO_FIXED( 0.1094020), SR_FLOAT_TO_FIXED( 0.336691), SR_FLOAT_TO_FIXED( 0.956759),
        SR_FLOAT_TO_FIXED(-0.2864070), SR_FLOAT_TO_FIXED( 0.208094), SR_FLOAT_TO_FIXED( 0.956759),
        SR_FLOAT_TO_FIXED(-0.2864070), SR_FLOAT_TO_FIXED(-0.208094), SR_FLOAT_TO_FIXED( 0.956759),
        SR_FLOAT_TO_FIXED( 0.1094020), SR_FLOAT_TO_FIXED(-0.336691), SR_FLOAT_TO_FIXED( 0.956759),
        SR_FLOAT_TO_FIXED( 0.9838640), SR_FLOAT_TO_FIXED( 0.208094), SR_FLOAT_TO_FIXED( 0.171694),
        SR_FLOAT_TO_FIXED( 0.8068300), SR_FLOAT_TO_FIXED( 0.336691), SR_FLOAT_TO_FIXED( 0.525734),
        SR_FLOAT_TO_FIXED( 0.6974280), SR_FLOAT_TO_FIXED( 0.000000), SR_FLOAT_TO_FIXED( 0.744537),
        SR_FLOAT_TO_FIXED( 0.8068300), SR_FLOAT_TO_FIXED(-0.336691), SR_FLOAT_TO_FIXED( 0.525734),
        SR_FLOAT_TO_FIXED( 0.9838640), SR_FLOAT_TO_FIXED(-0.208094), SR_FLOAT_TO_FIXED( 0.171694),
        SR_FLOAT_TO_FIXED( 0.1061110), SR_FLOAT_TO_FIXED( 1.000000), SR_FLOAT_TO_FIXED( 0.171694),
        SR_FLOAT_TO_FIXED(-0.0708946), SR_FLOAT_TO_FIXED( 0.871403), SR_FLOAT_TO_FIXED( 0.525734),
        SR_FLOAT_TO_FIXED( 0.2155130), SR_FLOAT_TO_FIXED( 0.663309), SR_FLOAT_TO_FIXED( 0.744537),
        SR_FLOAT_TO_FIXED( 0.5695520), SR_FLOAT_TO_FIXED( 0.663309), SR_FLOAT_TO_FIXED( 0.525734),
        SR_FLOAT_TO_FIXED( 0.5019480), SR_FLOAT_TO_FIXED( 0.871403), SR_FLOAT_TO_FIXED( 0.171694),
        SR_FLOAT_TO_FIXED(-0.9182810), SR_FLOAT_TO_FIXED( 0.409953), SR_FLOAT_TO_FIXED( 0.171694),
        SR_FLOAT_TO_FIXED(-0.8506480), SR_FLOAT_TO_FIXED( 0.201859), SR_FLOAT_TO_FIXED( 0.525734),
        SR_FLOAT_TO_FIXED(-0.5642410), SR_FLOAT_TO_FIXED( 0.409953), SR_FLOAT_TO_FIXED( 0.744537),
        SR_FLOAT_TO_FIXED(-0.4548390), SR_FLOAT_TO_FIXED( 0.746644), SR_FLOAT_TO_FIXED( 0.525734),
        SR_FLOAT_TO_FIXED(-0.6736430), SR_FLOAT_TO_FIXED( 0.746644), SR_FLOAT_TO_FIXED( 0.171694),
        SR_FLOAT_TO_FIXED(-0.6736430), SR_FLOAT_TO_FIXED(-0.746644), SR_FLOAT_TO_FIXED( 0.171694),
        SR_FLOAT_TO_FIXED(-0.4548390), SR_FLOAT_TO_FIXED(-0.746644), SR_FLOAT_TO_FIXED( 0.525734),
        SR_FLOAT_TO_FIXED(-0.5642410), SR_FLOAT_TO_FIXED(-0.409953), SR_FLOAT_TO_FIXED( 0.744537),
        SR_FLOAT_TO_FIXED(-0.8506480), SR_FLOAT_TO_FIXED(-0.201859), SR_FLOAT_TO_FIXED( 0.525734),
        SR_FLOAT_TO_FIXED(-0.9182810), SR_FLOAT_TO_FIXED(-0.409953), SR_FLOAT_TO_FIXED( 0.171694),
        SR_FLOAT_TO_FIXED( 0.5019480), SR_FLOAT_TO_FIXED(-0.871403), SR_FLOAT_TO_FIXED( 0.171694),
        SR_FLOAT_TO_FIXED( 0.5695520), SR_FLOAT_TO_FIXED(-0.663309), SR_FLOAT_TO_FIXED( 0.525734),
        SR_FLOAT_TO_FIXED( 0.2155130), SR_FLOAT_TO_FIXED(-0.663309), SR_FLOAT_TO_FIXED( 0.744537),
        SR_FLOAT_TO_FIXED(-0.0708946), SR_FLOAT_TO_FIXED(-0.871403), SR_FLOAT_TO_FIXED( 0.525734),
        SR_FLOAT_TO_FIXED( 0.1061110), SR_FLOAT_TO_FIXED(-1.000000), SR_FLOAT_TO_FIXED( 0.171694),
        SR_FLOAT_TO_FIXED( 0.2864070), SR_FLOAT_TO_FIXED( 0.208094), SR_FLOAT_TO_FIXED(-0.956759),
        SR_FLOAT_TO_FIXED(-0.1094020), SR_FLOAT_TO_FIXED( 0.336691), SR_FLOAT_TO_FIXED(-0.956759),
        SR_FLOAT_TO_FIXED(-0.3540400), SR_FLOAT_TO_FIXED( 0.000000), SR_FLOAT_TO_FIXED(-0.956759),
        SR_FLOAT_TO_FIXED(-0.1094020), SR_FLOAT_TO_FIXED(-0.336691), SR_FLOAT_TO_FIXED(-0.956759),
        SR_FLOAT_TO_FIXED( 0.2864070), SR_FLOAT_TO_FIXED(-0.208094), SR_FLOAT_TO_FIXED(-0.956759),
        SR_FLOAT_TO_FIXED( 0.6736430), SR_FLOAT_TO_FIXED( 0.746644), SR_FLOAT_TO_FIXED(-0.171694),
        SR_FLOAT_TO_FIXED( 0.4548390), SR_FLOAT_TO_FIXED( 0.746644), SR_FLOAT_TO_FIXED(-0.525734),
        SR_FLOAT_TO_FIXED( 0.5642410), SR_FLOAT_TO_FIXED( 0.409953), SR_FLOAT_TO_FIXED(-0.744537),
        SR_FLOAT_TO_FIXED( 0.8506480), SR_FLOAT_TO_FIXED( 0.201859), SR_FLOAT_TO_FIXED(-0.525734),
        SR_FLOAT_TO_FIXED( 0.9182810), SR_FLOAT_TO_FIXED( 0.409953), SR_FLOAT_TO_FIXED(-0.171694),
        SR_FLOAT_TO_FIXED(-0.5019480), SR_FLOAT_TO_FIXED( 0.871403), SR_FLOAT_TO_FIXED(-0.171694),
        SR_FLOAT_TO_FIXED(-0.5695520), SR_FLOAT_TO_FIXED( 0.663309), SR_FLOAT_TO_FIXED(-0.525734),
        SR_FLOAT_TO_FIXED(-0.2155130), SR_FLOAT_TO_FIXED( 0.663309), SR_FLOAT_TO_FIXED(-0.744537),
        SR_FLOAT_TO_FIXED( 0.0708946), SR_FLOAT_TO_FIXED( 0.871403), SR_FLOAT_TO_FIXED(-0.525734),
        SR_FLOAT_TO_FIXED(-0.1061110), SR_FLOAT_TO_FIXED( 1.000000), SR_FLOAT_TO_FIXED(-0.171694),
        SR_FLOAT_TO_FIXED(-0.9838640), SR_FLOAT_TO_FIXED(-0.208094), SR_FLOAT_TO_FIXED(-0.171694),
        SR_FLOAT_TO_FIXED(-0.8068300), SR_FLOAT_TO_FIXED(-0.336691), SR_FLOAT_TO_FIXED(-0.525734),
        SR_FLOAT_TO_FIXED(-0.6974280), SR_FLOAT_TO_FIXED( 0.000000), SR_FLOAT_TO_FIXED(-0.744537),
        SR_FLOAT_TO_FIXED(-0.8068300), SR_FLOAT_TO_FIXED( 0.336691), SR_FLOAT_TO_FIXED(-0.525734),
        SR_FLOAT_TO_FIXED(-0.9838640), SR_FLOAT_TO_FIXED( 0.208094), SR_FLOAT_TO_FIXED(-0.171694),
        SR_FLOAT_TO_FIXED(-0.1061110), SR_FLOAT_TO_FIXED(-1.000000), SR_FLOAT_TO_FIXED(-0.171694),
        SR_FLOAT_TO_FIXED( 0.0708946), SR_FLOAT_TO_FIXED(-0.871403), SR_FLOAT_TO_FIXED(-0.525734),
        SR_FLOAT_TO_FIXED(-0.2155130), SR_FLOAT_TO_FIXED(-0.663309), SR_FLOAT_TO_FIXED(-0.744537),
        SR_FLOAT_TO_FIXED(-0.5695520), SR_FLOAT_TO_FIXED(-0.663309), SR_FLOAT_TO_FIXED(-0.525734),
        SR_FLOAT_TO_FIXED(-0.5019480), SR_FLOAT_TO_FIXED(-0.871403), SR_FLOAT_TO_FIXED(-0.171694),
        SR_FLOAT_TO_FIXED( 0.9182810), SR_FLOAT_TO_FIXED(-0.409953), SR_FLOAT_TO_FIXED(-0.171694),
        SR_FLOAT_TO_FIXED( 0.8506480), SR_FLOAT_TO_FIXED(-0.201859), SR_FLOAT_TO_FIXED(-0.525734),
        SR_FLOAT_TO_FIXED( 0.5642410), SR_FLOAT_TO_FIXED(-0.409953), SR_FLOAT_TO_FIXED(-0.744537),
        SR_FLOAT_TO_FIXED( 0.4548390), SR_FLOAT_TO_FIXED(-0.746644), SR_FLOAT_TO_FIXED(-0.525734),
        SR_FLOAT_TO_FIXED( 0.6736430), SR_FLOAT_TO_FIXED(-0.746644), SR_FLOAT_TO_FIXED(-0.171694),
    };
    static const sr_fixed_t normals[] PROGMEM = {
        SR_FLOAT_TO_FIXED( 0.00000000000000), SR_FLOAT_TO_FIXED( 0.00000000000000), SR_FLOAT_TO_FIXED( 1.00000000000000),
        SR_FLOAT_TO_FIXED( 0.89441539095700), SR_FLOAT_TO_FIXED( 0.00001917025027), SR_FLOAT_TO_FIXED( 0.44723719439660),
        SR_FLOAT_TO_FIXED( 0.27642729923598), SR_FLOAT_TO_FIXED( 0.85065493690761), SR_FLOAT_TO_FIXED( 0.44718466716986),
        SR_FLOAT_TO_FIXED(-0.72362020604506), SR_FLOAT_TO_FIXED( 0.52570202455605), SR_FLOAT_TO_FIXED( 0.44722609358240),
        SR_FLOAT_TO_FIXED(-0.72360587902636), SR_FLOAT_TO_FIXED(-0.52574223781866), SR_FLOAT_TO_FIXED( 0.44720200269220),
        SR_FLOAT_TO_FIXED( 0.27638593075500), SR_FLOAT_TO_FIXED(-0.85065356028518), SR_FLOAT_TO_FIXED( 0.44721285497494),
        SR_FLOAT_TO_FIXED( 0.00000000000000), SR_FLOAT_TO_FIXED( 0.00000000000000), SR_FLOAT_TO_FIXED(-1.00000000000000),
        SR_FLOAT_TO_FIXED( 0.72360587902636), SR_FLOAT_TO_FIXED( 0.52574223781866), SR_FLOAT_TO_FIXED(-0.44720200269220),
        SR_FLOAT_TO_FIXED(-0.27638593075500), SR_FLOAT_TO_FIXED( 0.85065356028518), SR_FLOAT_TO_FIXED(-0.44721285497494),
        SR_FLOAT_TO_FIXED(-0.89441539095700), SR_FLOAT_TO_FIXED(-0.00001917025027), SR_FLOAT_TO_FIXED(-0.44723719439660),
        SR_FLOAT_TO_FIXED(-0.27642729923598), SR_FLOAT_TO_FIXED(-0.85065493690761), SR_FLOAT_TO_FIXED(-0.44718466716986),
        SR_FLOAT_TO_FIXED( 0.72362020604506), SR_FLOAT_TO_FIXED(-0.52570202455605), SR_FLOAT_TO_FIXED(-0.44722609358240),
        SR_FLOAT_TO_FIXED( 0.49107642820318), SR_FLOAT_TO_FIXED(-0.35681350557458), SR_FLOAT_TO_FIXED( 0.79468740011579),
        SR_FLOAT_TO_FIXED(-0.18756883328377), SR_FLOAT_TO_FIXED(-0.57731623838094), SR_FLOAT_TO_FIXED( 0.79468477629954),
        SR_FLOAT_TO_FIXED(-0.60701790347468), SR_FLOAT_TO_FIXED( 0.00000000000000), SR_FLOAT_TO_FIXED( 0.79468815573230),
        SR_FLOAT_TO_FIXED(-0.18756259434432), SR_FLOAT_TO_FIXED( 0.57729703561152), SR_FLOAT_TO_FIXED( 0.79470019873974),
        SR_FLOAT_TO_FIXED( 0.49111340518213), SR_FLOAT_TO_FIXED( 0.35684037284967), SR_FLOAT_TO_FIXED( 0.79465248477239),
        SR_FLOAT_TO_FIXED( 0.79463445169179), SR_FLOAT_TO_FIXED( 0.57736421072492), SR_FLOAT_TO_FIXED( 0.18763436880932),
        SR_FLOAT_TO_FIXED( 0.30354616340197), SR_FLOAT_TO_FIXED( 0.93416647834558), SR_FLOAT_TO_FIXED(-0.18759722124639),
        SR_FLOAT_TO_FIXED(-0.30348886094181), SR_FLOAT_TO_FIXED( 0.93417345681145), SR_FLOAT_TO_FIXED( 0.18765517278558),
        SR_FLOAT_TO_FIXED(-0.98224206328333), SR_FLOAT_TO_FIXED(-0.00003577882070), SR_FLOAT_TO_FIXED( 0.18761803707741),
        SR_FLOAT_TO_FIXED(-0.79464151031124), SR_FLOAT_TO_FIXED( 0.57738227022357), SR_FLOAT_TO_FIXED(-0.18754888461878),
        SR_FLOAT_TO_FIXED(-0.30356705438895), SR_FLOAT_TO_FIXED(-0.93415709693818), SR_FLOAT_TO_FIXED( 0.18761013226810),
        SR_FLOAT_TO_FIXED( 0.30354854647971), SR_FLOAT_TO_FIXED(-0.93417381229213), SR_FLOAT_TO_FIXED(-0.18755684033819),
        SR_FLOAT_TO_FIXED( 0.79467659160568), SR_FLOAT_TO_FIXED(-0.57732106158798), SR_FLOAT_TO_FIXED( 0.18758866330593),
        SR_FLOAT_TO_FIXED( 0.98224593969936), SR_FLOAT_TO_FIXED( 0.00000000000000), SR_FLOAT_TO_FIXED(-0.18759774504009),
        SR_FLOAT_TO_FIXED(-0.79462738580096), SR_FLOAT_TO_FIXED(-0.57737200742997), SR_FLOAT_TO_FIXED(-0.18764030156506),
        SR_FLOAT_TO_FIXED( 0.18756259434432), SR_FLOAT_TO_FIXED( 0.57729703561152), SR_FLOAT_TO_FIXED(-0.79470019873974),
        SR_FLOAT_TO_FIXED(-0.49111340518213), SR_FLOAT_TO_FIXED( 0.35684037284967), SR_FLOAT_TO_FIXED(-0.79465248477239),
        SR_FLOAT_TO_FIXED( 0.60701790347468), SR_FLOAT_TO_FIXED( 0.00000000000000), SR_FLOAT_TO_FIXED(-0.79468815573230),
        SR_FLOAT_TO_FIXED( 0.18756883328377), SR_FLOAT_TO_FIXED(-0.57731623838094), SR_FLOAT_TO_FIXED(-0.79468477629954),
        SR_FLOAT_TO_FIXED(-0.49107642820318), SR_FLOAT_TO_FIXED(-0.35681350557458), SR_FLOAT_TO_FIXED(-0.79468740011579),
    };
    static const int16_t texcoords0[] PROGMEM = {
        0, 0,
    };
    static const uint8_t colors[] PROGMEM = {
        255, 255, 255, 255,
    };
    static const vertex_t strips[] PROGMEM = {
        {  0,  0 }, {  1,  0 }, {  4,  0 }, {  3,  0 }, {  2,  0 },
        {  5,  1 }, {  6,  1 }, {  9,  1 }, {  8,  1 }, {  7,  1 },
        { 10,  2 }, { 11,  2 }, { 14,  2 }, { 13,  2 }, { 12,  2 },
        { 15,  3 }, { 16,  3 }, { 19,  3 }, { 18,  3 }, { 17,  3 },
        { 20,  4 }, { 21,  4 }, { 24,  4 }, { 23,  4 }, { 22,  4 },
        { 25,  5 }, { 26,  5 }, { 29,  5 }, { 28,  5 }, { 27,  5 },
        { 34,  6 }, { 33,  6 }, { 30,  6 }, { 31,  6 }, { 32,  6 },
        { 39,  7 }, { 38,  7 }, { 35,  7 }, { 36,  7 }, { 37,  7 },
        { 44,  8 }, { 43,  8 }, { 40,  8 }, { 41,  8 }, { 42,  8 },
        { 49,  9 }, { 48,  9 }, { 45,  9 }, { 46,  9 }, { 47,  9 },
        { 54, 10 }, { 53, 10 }, { 50, 10 }, { 51, 10 }, { 52, 10 },
        { 59, 11 }, { 58, 11 }, { 55, 11 }, { 56, 11 }, { 57, 11 },
        {  0, 12 }, {  4, 12 }, {  7, 12 }, {  8, 12 }, { 26, 12 }, { 27, 12 },
        {  4, 13 }, {  3, 13 }, { 27, 13 }, { 28, 13 }, { 21, 13 }, { 22, 13 },
        {  3, 14 }, {  2, 14 }, { 22, 14 }, { 23, 14 }, { 16, 14 }, { 17, 14 },
        {  2, 15 }, {  1, 15 }, { 17, 15 }, { 18, 15 }, { 11, 15 }, { 12, 15 },
        {  1, 16 }, {  0, 16 }, { 12, 16 }, { 13, 16 }, {  6, 16 }, {  7, 16 },
        {  6, 17 }, {  5, 17 }, { 13, 17 }, { 14, 17 }, { 35, 17 }, { 39, 17 },
        { 35, 18 }, { 36, 18 }, { 14, 18 }, { 10, 18 }, { 44, 18 }, { 43, 18 },
        { 44, 19 }, { 40, 19 }, { 10, 19 }, { 11, 19 }, { 18, 19 }, { 19, 19 },
        { 16, 20 }, { 15, 20 }, { 23, 20 }, { 24, 20 }, { 45, 20 }, { 49, 20 },
        { 15, 21 }, { 19, 21 }, { 49, 21 }, { 48, 21 }, { 41, 21 }, { 40, 21 },
        { 21, 22 }, { 20, 22 }, { 28, 22 }, { 29, 22 }, { 50, 22 }, { 54, 22 },
        { 50, 23 }, { 51, 23 }, { 29, 23 }, { 25, 23 }, { 59, 23 }, { 58, 23 },
        { 26, 24 }, { 25, 24 }, {  8, 24 }, {  9, 24 }, { 55, 24 }, { 59, 24 },
        {  5, 25 }, {  9, 25 }, { 39, 25 }, { 38, 25 }, { 56, 25 }, { 55, 25 },
        { 20, 26 }, { 24, 26 }, { 54, 26 }, { 53, 26 }, { 46, 26 }, { 45, 26 },
        { 30, 27 }, { 31, 27 }, { 37, 27 }, { 36, 27 }, { 43, 27 }, { 42, 27 },
        { 31, 28 }, { 32, 28 }, { 42, 28 }, { 41, 28 }, { 48, 28 }, { 47, 28 },
        { 34, 29 }, { 30, 29 }, { 57, 29 }, { 56, 29 }, { 38, 29 }, { 37, 29 },
        { 33, 30 }, { 34, 30 }, { 52, 30 }, { 51, 30 }, { 58, 30 }, { 57, 30 },
        { 32, 31 }, { 33, 31 }, { 47, 31 }, { 46, 31 }, { 53, 31 }, { 52, 31 },
    };
    static const uint16_t strip_lengths[] PROGMEM = {
        5,
        5,
        5,
        5,
        5,
        5,
        5,
        5,
        5,
        5,
        5,
        5,
        6,
        6,
        6,
        6,
        6,
        6,
        6,
        6,
        6,
        6,
        6,
        6,
        6,
        6,
        6,
        6,
        6,
        6,
        6,
        6,
    };
    static const mesh_t buckyball PROGMEM = {
        positions, sizeof(positions) / sizeof(positions[0]),
        normals, sizeof(normals) / sizeof(normals[0]),
        texcoords0, sizeof(texcoords0) / sizeof(texcoords0[0]),
        colors, sizeof(colors) / sizeof(colors[0]),
        strips, sizeof(strips) / sizeof(strips[0]),
        strip_lengths, sizeof(strip_lengths) / sizeof(strip_lengths[0]),
    };
    render_mesh(backbuffer, camera, light, material, &buckyball, sina, cosa);
}

void test_3d(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy)
{
    assert(backbuffer != NULL);

    static camera_t camera = { 0 };
    static light_t light = {
        { SR_FIXED_1 / 2, -SR_FIXED_1, SR_FIXED_1 },
        { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 },
    };
    static material_t gold = {
        { SR_FLOAT_TO_FIXED(0.329412), SR_FLOAT_TO_FIXED(0.223529), SR_FLOAT_TO_FIXED(0.027451) },
        { SR_FLOAT_TO_FIXED(0.780392), SR_FLOAT_TO_FIXED(0.568627), SR_FLOAT_TO_FIXED(0.113725) },
        { SR_FLOAT_TO_FIXED(0.992157), SR_FLOAT_TO_FIXED(0.941176), SR_FLOAT_TO_FIXED(0.807843) },
        SR_FLOAT_TO_FIXED(80),
        SR_FIXED_1,
    };

    // One-off prep
    if (camera.viewport.half_width == 0)
    {
        // Prepare the camera details
        camera.viewport.eye[0] = 0;
        camera.viewport.eye[1] = 0;
        camera.viewport.eye[2] = SR_FIXED_1 * 3;
        camera.viewport.half_width = SR_INT32_TO_FIXED(backbuffer->width) >> 1;
        camera.viewport.half_height = SR_INT32_TO_FIXED(backbuffer->height) >> 1;
        perspective_projection_matrix_init(
            &camera.projection,
            SR_INT32_TO_FIXED(60),
            SR_FIXED_DIV(camera.viewport.half_width, camera.viewport.half_height),
            SR_FLOAT_TO_FIXED(0.3f),
            SR_FLOAT_TO_FIXED(3.0f)
        );

        // Prepare the light
        sr_fixed_t* L = light.direction;
        sr_fixed_t l = sr_maths_reciprocal_sqrt(SR_FIXED_DOT3(L, L));
        L[0] = SR_FIXED_MUL(L[0], l);
        L[1] = SR_FIXED_MUL(L[1], l);
        L[2] = SR_FIXED_MUL(L[2], l);
    }

    camera.viewport.eye[0] = SR_FIXED_DIV(-ox, SR_FIXED_DIV(camera.viewport.half_width, camera.viewport.eye[2]));
    camera.viewport.eye[1] = SR_FIXED_DIV(-oy, SR_FIXED_DIV(camera.viewport.half_height, camera.viewport.eye[2]));

    // render_cube(backbuffer, &camera, &light, &gold, sina, cosa);
    render_buckyball(backbuffer, &camera, &light, &gold, sina, cosa);
    camera.viewport.eye[0] -= SR_FIXED_1 * 3;
    render_buckyball(backbuffer, &camera, &light, &gold, sina, cosa);
    camera.viewport.eye[0] += SR_FIXED_1 * 6;
    render_buckyball(backbuffer, &camera, &light, &gold, sina, cosa);
    camera.viewport.eye[0] = 0;
}

#define MESH_3D_IMPLEMENTATION
#include "mesh_3d.h"
