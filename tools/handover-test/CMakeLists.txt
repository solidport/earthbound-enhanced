# Hand-over test for the automatic launcher update (development only).
# Built by .github/workflows/handover-test.yml with librpxloader installed.
cmake_minimum_required(VERSION 3.13)
project(eb_handover_test C)

set(WUMS "${DEVKITPRO}/wums")
foreach(t main helper)
    add_executable(${t} ${t}.c)
    target_include_directories(${t} PRIVATE ${WUMS}/include)
    target_link_directories(${t} PRIVATE ${WUMS}/lib)
    target_link_libraries(${t} PRIVATE rpxloader)
    wut_create_rpx(${t})
endforeach()
wut_create_wuhb(main NAME "EB hand-over test" SHORTNAME "EB hand-over test" AUTHOR "EarthBound Enhanced")
