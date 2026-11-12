/* Compiles the Nuklear demo sources as C, in their own translation unit: they
 * don't build as C++ (implicit int to enum conversions), so app.cpp can't
 * #include them. */
#include "../external/Nuklear-4.13.4/demo/demo.c"
