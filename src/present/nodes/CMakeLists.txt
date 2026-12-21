# The node screens' present side (projects/node-screens): the words and rules that fill the view's node types, and
# the controllers that read the node relays and answer the pages' actions. GUI-free.
pp_browser_add_feature_library(pp_dude_present_nodes
  SOURCES
    NodeAddPage.cpp
    NodeFill.cpp
    NodeEndPage.cpp
    NodePayPage.cpp
    NodePricePage.cpp
    NodeSharePage.cpp
    NodesController.cpp
  PUBLIC_LIBS
    pp_dude_present_settings
    pp_dude_view)

pp_add_test_subdirectory(tests)
