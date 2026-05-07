INCLUDE(../../../../cmake/macros.cmake)

ADD_SDLIB_INCLUDEDIR(portability)

IF(WIN32)
    ADD_DEFINITIONS(-DSIMUV5_DLL)
ENDIF(WIN32)

IF(MSVC)
    SET(CMAKE_MODULE_LINKER_FLAGS_DEBUG "${CMAKE_MODULE_LINKER_FLAGS_DEBUG} /NODEFAULTLIB:msvcrt.lib")
ENDIF(MSVC)

SET(SIMU_SOURCES aero.cpp atmosphere.cpp axle.cpp brake.cpp car.cpp can_adapter.cpp can_manager.cpp categories.cpp
                 collide.cpp differential.cpp engine.cpp simu.cpp simulationOptions.cpp
                 steer.cpp susp.cpp transmission.cpp wheel.cpp
                 simuv5.cpp)
SET(SIMU_HEADERS aero.h axle.h brake.h carstruct.h differential.h engine.h
                 options.h sim.h simulationOptions.h steer.h susp.h transmission.h
                 wheel.h simuv5.h)

ADD_PLIB_INCLUDEDIR()
ADD_INTERFACE_INCLUDEDIR()
ADD_SDLIB_INCLUDEDIR(math tgf robottools)

SD_ADD_LIBRARY(simuv5 MODULE ${SIMU_SOURCES} ${SIMU_HEADERS})

# ↓ JETZT erst, nachdem das Target existiert
set_property(TARGET simuv5 PROPERTY CXX_STANDARD 17)          # PROPERTY (singular!) statt PROPERTIES
target_compile_features(simuv5 PRIVATE cxx_std_17)

ADD_SDLIB_LIBRARY(simuv5 portability tgf robottools solid)

SD_INSTALL_FILES(LIB modules/simu TARGETS simuv5)

