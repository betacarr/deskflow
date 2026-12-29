# SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
# SPDX-License-Identifier: MIT

if(WIN32)
  set(extra_libs version)
endif()

create_test(
  NAME ServerProxyTests
  DEPENDS client
  LIBS arch base io mt net platform server app ${extra_libs}
  SOURCE ServerProxyTests.cpp
  WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/src/lib/client"
)

if(APPLE)
  create_test(
    NAME ClientPointerTests
    DEPENDS client
    LIBS arch base io mt net platform server app
    SOURCE ClientPointerTests.cpp
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/src/lib/client"
  )
  set_tests_properties(ClientPointerTests PROPERTIES ENVIRONMENT "DESKFLOW_MAC_LOCAL_POINTER=1")
  add_test(NAME ClientPointerDefaultTests COMMAND $<TARGET_FILE:ClientPointerTests>
           WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/src/lib/client")
  set_tests_properties(ClientPointerDefaultTests PROPERTIES ENVIRONMENT "DESKFLOW_MAC_LOCAL_POINTER=0")
endif()
