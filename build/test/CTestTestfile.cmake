# CMake generated Testfile for 
# Source directory: /home/auhnewzhong/thread_pool/test
# Build directory: /home/auhnewzhong/thread_pool/build/test
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
add_test(thread_pool_test "/home/auhnewzhong/thread_pool/build/test/thread_pool_test")
set_tests_properties(thread_pool_test PROPERTIES  _BACKTRACE_TRIPLES "/home/auhnewzhong/thread_pool/test/CMakeLists.txt;24;add_test;/home/auhnewzhong/thread_pool/test/CMakeLists.txt;0;")
subdirs("../googletest-build")
