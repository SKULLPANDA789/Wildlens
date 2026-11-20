# CMake generated Testfile for 
# Source directory: C:/Users/BHUVAN BAPAT/Downloads/WILDLENS_OPTIMAL_CLAUDE_SPEC
# Build directory: C:/Users/BHUVAN BAPAT/Downloads/WILDLENS_OPTIMAL_CLAUDE_SPEC/build
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
if(CTEST_CONFIGURATION_TYPE MATCHES "^([Dd][Ee][Bb][Uu][Gg])$")
  add_test("logic" "C:/Users/BHUVAN BAPAT/Downloads/WILDLENS_OPTIMAL_CLAUDE_SPEC/build/Debug/wl_tests.exe")
  set_tests_properties("logic" PROPERTIES  WORKING_DIRECTORY "C:/Users/BHUVAN BAPAT/Downloads/WILDLENS_OPTIMAL_CLAUDE_SPEC" _BACKTRACE_TRIPLES "C:/Users/BHUVAN BAPAT/Downloads/WILDLENS_OPTIMAL_CLAUDE_SPEC/CMakeLists.txt;55;add_test;C:/Users/BHUVAN BAPAT/Downloads/WILDLENS_OPTIMAL_CLAUDE_SPEC/CMakeLists.txt;0;")
elseif(CTEST_CONFIGURATION_TYPE MATCHES "^([Rr][Ee][Ll][Ee][Aa][Ss][Ee])$")
  add_test("logic" "C:/Users/BHUVAN BAPAT/Downloads/WILDLENS_OPTIMAL_CLAUDE_SPEC/build/Release/wl_tests.exe")
  set_tests_properties("logic" PROPERTIES  WORKING_DIRECTORY "C:/Users/BHUVAN BAPAT/Downloads/WILDLENS_OPTIMAL_CLAUDE_SPEC" _BACKTRACE_TRIPLES "C:/Users/BHUVAN BAPAT/Downloads/WILDLENS_OPTIMAL_CLAUDE_SPEC/CMakeLists.txt;55;add_test;C:/Users/BHUVAN BAPAT/Downloads/WILDLENS_OPTIMAL_CLAUDE_SPEC/CMakeLists.txt;0;")
elseif(CTEST_CONFIGURATION_TYPE MATCHES "^([Mm][Ii][Nn][Ss][Ii][Zz][Ee][Rr][Ee][Ll])$")
  add_test("logic" "C:/Users/BHUVAN BAPAT/Downloads/WILDLENS_OPTIMAL_CLAUDE_SPEC/build/MinSizeRel/wl_tests.exe")
  set_tests_properties("logic" PROPERTIES  WORKING_DIRECTORY "C:/Users/BHUVAN BAPAT/Downloads/WILDLENS_OPTIMAL_CLAUDE_SPEC" _BACKTRACE_TRIPLES "C:/Users/BHUVAN BAPAT/Downloads/WILDLENS_OPTIMAL_CLAUDE_SPEC/CMakeLists.txt;55;add_test;C:/Users/BHUVAN BAPAT/Downloads/WILDLENS_OPTIMAL_CLAUDE_SPEC/CMakeLists.txt;0;")
elseif(CTEST_CONFIGURATION_TYPE MATCHES "^([Rr][Ee][Ll][Ww][Ii][Tt][Hh][Dd][Ee][Bb][Ii][Nn][Ff][Oo])$")
  add_test("logic" "C:/Users/BHUVAN BAPAT/Downloads/WILDLENS_OPTIMAL_CLAUDE_SPEC/build/RelWithDebInfo/wl_tests.exe")
  set_tests_properties("logic" PROPERTIES  WORKING_DIRECTORY "C:/Users/BHUVAN BAPAT/Downloads/WILDLENS_OPTIMAL_CLAUDE_SPEC" _BACKTRACE_TRIPLES "C:/Users/BHUVAN BAPAT/Downloads/WILDLENS_OPTIMAL_CLAUDE_SPEC/CMakeLists.txt;55;add_test;C:/Users/BHUVAN BAPAT/Downloads/WILDLENS_OPTIMAL_CLAUDE_SPEC/CMakeLists.txt;0;")
else()
  add_test("logic" NOT_AVAILABLE)
endif()
subdirs("third_party/glfw")
subdirs("third_party/meshoptimizer")
