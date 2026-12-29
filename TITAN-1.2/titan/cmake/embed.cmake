# cmake -DINPUT=<net file> -DOUTPUT=<cpp file> -P embed.cmake
if(EXISTS "${INPUT}")
  file(READ "${INPUT}" hex HEX)
  string(LENGTH "${hex}" length)
  math(EXPR size "${length} / 2")
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${hex}")
else()
  set(size 1)
  set(bytes "0")
endif()
file(WRITE "${OUTPUT}" "#include <cstddef>
namespace titan::nnue {
extern const unsigned char EmbeddedNet[] = {${bytes}};
extern const std::size_t EmbeddedNetSize = ${size};
}
")
