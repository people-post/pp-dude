# The document readers' libFuzzer targets (projects/in-app-reader IR005; cmake/Fuzz.cmake): each reader's sources
# compiled in, and the view's markup of their blocks (BlockChecks.h); its seeds under corpus/<target>.
set(readers
    ${CMAKE_CURRENT_SOURCE_DIR}/../CjkRadicals.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../DocumentBlocks.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../DocumentBytes.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../HtmlText.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../PdfFilters.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../PdfFonts.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../PdfObjects.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../PdfText.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../SvgFigure.cpp
    ${PROJECT_SOURCE_DIR}/src/view/document/DocumentMarkup.cpp)

foreach(target document_bytes_fuzz text_blocks_fuzz markdown_blocks_fuzz html_blocks_fuzz pdf_blocks_fuzz)
  pp_add_fuzz_target(${target}
    SOURCES ${target}.cpp ${readers}
    LIBS ZLIB::ZLIB
    CORPUS "${CMAKE_CURRENT_SOURCE_DIR}/corpus/${target}")
endforeach()

# The figure allowlist on its own (IR010), each figure it keeps then drawn by the renderer the page uses (lunasvg) at a
# quarter of its size, its text in the app's font.
pp_add_fuzz_target(svg_figure_fuzz
  SOURCES svg_figure_fuzz.cpp ${readers}
  LIBS ZLIB::ZLIB lunasvg::lunasvg
  CORPUS "${CMAKE_CURRENT_SOURCE_DIR}/corpus/svg_figure_fuzz")
target_compile_definitions(svg_figure_fuzz PRIVATE PP_BROWSER_ASSETS_DIR="${PROJECT_SOURCE_DIR}/assets")
