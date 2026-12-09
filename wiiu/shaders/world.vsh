; World shader, vertex part: position (x, y, z) times the camera matrix,
; colour and fog for the pixel part. Assembled with latte-assembler (see
; build.sh); the comments starting with $ set the shader's registers.
; $MODE = "UniformRegister"

; $SPI_VS_OUT_CONFIG.VS_EXPORT_COUNT = 2
; $NUM_SPI_VS_OUT_ID = 1
; v_color (colour, already darkened by the fog)
; $SPI_VS_OUT_ID[0].SEMANTIC_0 = 0
; v_texcoord
; $SPI_VS_OUT_ID[0].SEMANTIC_1 = 1
; v_fogadd (the fog colour's share)
; $SPI_VS_OUT_ID[0].SEMANTIC_2 = 2

; C0-C3
; $UNIFORM_VARS[0].name = "u_matrix"
; $UNIFORM_VARS[0].type = "mat4"
; $UNIFORM_VARS[0].count = 1
; $UNIFORM_VARS[0].block = -1
; $UNIFORM_VARS[0].offset = 0
; C4: x = fog start, y = 1 / (fog end - fog start)
; $UNIFORM_VARS[1].name = "u_fog"
; $UNIFORM_VARS[1].type = "vec4"
; $UNIFORM_VARS[1].count = 1
; $UNIFORM_VARS[1].block = -1
; $UNIFORM_VARS[1].offset = 16
; C5: fog colour
; $UNIFORM_VARS[2].name = "u_fogcolor"
; $UNIFORM_VARS[2].type = "vec4"
; $UNIFORM_VARS[2].count = 1
; $UNIFORM_VARS[2].block = -1
; $UNIFORM_VARS[2].offset = 20
; C6: x = the least depth (0: never cut by the near plane, as for people
; close to the camera; very negative: cut, as for walls between the camera
; and Ness)
; $UNIFORM_VARS[3].name = "u_zmin"
; $UNIFORM_VARS[3].type = "vec4"
; $UNIFORM_VARS[3].count = 1
; $UNIFORM_VARS[3].block = -1
; $UNIFORM_VARS[3].offset = 24

; R1
; $ATTRIB_VARS[0].name = "a_position"
; $ATTRIB_VARS[0].type = "vec3"
; $ATTRIB_VARS[0].location = 0
; R2
; $ATTRIB_VARS[1].name = "a_color"
; $ATTRIB_VARS[1].type = "vec4"
; $ATTRIB_VARS[1].location = 1
; R3
; $ATTRIB_VARS[2].name = "a_texcoord"
; $ATTRIB_VARS[2].type = "vec2"
; $ATTRIB_VARS[2].location = 2

00 CALL_FS NO_BARRIER
01 ALU: ADDR(32) CNT(29)
    0  x: MUL    ____,   1.0f, C3.x
       y: MUL    ____,   1.0f, C3.y
       z: MUL    ____,   1.0f, C3.z
       w: MUL    ____,   1.0f, C3.w
    1  x: MULADD R127.x, R1.z, C2.x, PV0.x
       y: MULADD R127.y, R1.z, C2.y, PV0.y
       z: MULADD R127.z, R1.z, C2.z, PV0.z
       w: MULADD R127.w, R1.z, C2.w, PV0.w
    2  x: MULADD R127.x, R1.y, C1.x, PV1.x
       y: MULADD R127.y, R1.y, C1.y, PV1.y
       z: MULADD R127.z, R1.y, C1.z, PV1.z
       w: MULADD R127.w, R1.y, C1.w, PV1.w
    3  x: MULADD R1.x,   R1.x, C0.x, PV2.x
       y: MULADD R1.y,   R1.x, C0.y, PV2.y
       z: MULADD R1.z,   R1.x, C0.z, PV2.z
       w: MULADD R1.w,   R1.x, C0.w, PV2.w
    4  z: MAX    R1.z,   PV3.z, C6.x
    5  x: ADD    R127.x, R1.w, -C4.x
    6  x: MUL    R127.x, PV5.x, C4.y CLAMP
    7  y: ADD    R127.y, 1.0f, -PV6.x
    8  x: MUL    R2.x,   R2.x, PV7.y
       y: MUL    R2.y,   R2.y, PV7.y
       z: MUL    R2.z,   R2.z, PV7.y
    9  x: MUL    R4.x,   C5.x, R127.x
       y: MUL    R4.y,   C5.y, R127.x
       z: MUL    R4.z,   C5.z, R127.x
02 EXP_DONE: POS0, R1
03 EXP: PARAM0, R2 NO_BARRIER
04 EXP: PARAM1, R3.xy00 NO_BARRIER
05 EXP_DONE: PARAM2, R4.xyz0 NO_BARRIER
END_OF_PROGRAM
