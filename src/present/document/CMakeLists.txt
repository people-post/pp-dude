# Document pages (document/): a file shown on a page of its own, pushed like any page. The formats it reads (text,
# Markdown, HTML, PDF) are plain functions; the PDF's compressed streams are inflated with pp-cpp-third-party's zlib;
# lunasvg (the engine's SVG renderer) is given the app's fonts for a document's figures.
pp_browser_add_feature_library(pp_dude_present_document
  SOURCES
    CjkRadicals.cpp
    DocumentBlocks.cpp
    DocumentBytes.cpp
    DocumentPages.cpp
    HtmlText.cpp
    PdfFilters.cpp
    PdfFonts.cpp
    PdfObjects.cpp
    PdfText.cpp
    SvgFigure.cpp
  PUBLIC_LIBS
    pp_dude_view
  PRIVATE_LIBS
    ZLIB::ZLIB
    lunasvg::lunasvg)

pp_add_test_subdirectory(tests)

# The readers' libFuzzer targets (-DPP_FUZZ=ON, cmake/Fuzz.cmake; IR005).
if(PP_FUZZ)
  add_subdirectory(fuzz)
endif()
