# Copyright (c) Meta Platforms, Inc. and affiliates.
#
# This source code is licensed under the MIT license found in the
# LICENSE file in the root directory of this source tree.

# Define library \p name, which provides Hermes wrapped in the C-API. \p vm is
# the complete static VM to link. hermesVMRuntime only contains the VM itself,
# without the compiler and the support libraries that it depends on.
function(add_hermes_abi_library name vm)
  add_library(${name} hermes_vtable.cpp c_compat.c)
  target_link_libraries(${name} PRIVATE ${vm})
  target_include_directories(${name} PUBLIC ..)
  target_link_options(${name} PRIVATE ${HERMES_EXTRA_LINKER_FLAGS})

  # TODO: Handle building with EXCEPTION_ON_OOM.
  if(HERMES_ENABLE_EH_RTTI)
    message(WARNING "Using the ABI with exceptions enabled is not supported.")
  elseif (GCC_COMPATIBLE)
    target_compile_options(${name} PRIVATE -fno-rtti -fno-exceptions)
  elseif (MSVC)
    target_compile_options(${name} PRIVATE /GR- /EHs-c-)
  endif()
endfunction()

add_hermes_abi_library(hermesabi hermesvm_a)
if(HERMES_ENABLE_DIRECT_BCGEN)
  # The same C-API on the VM that compiles source with DirectBCGen only.
  add_hermes_abi_library(hermesabidirect hermesvmdirect_a)
endif()

# Define the library for the C++ wrapper that wraps our C-API to provide a JSI
# interface. Note that this does not take a dependency on hermesabi, an
# integrator will instantiate the wrapper with an instance of the C-API.
add_library(hermesABIRuntimeWrapper STATIC HermesABIRuntimeWrapper.cpp)
target_include_directories(hermesABIRuntimeWrapper PUBLIC ..)
target_link_libraries(hermesABIRuntimeWrapper PUBLIC jsi hermesPublic)
