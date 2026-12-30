# Makefile minimo -- no depende de CMake ni de ningun gestor de
# paquetes, solo de un compilador C++ con soporte C++17 (g++ o
# clang++). Pensado para un entorno sin internet: nada aqui se
# descarga, todo el proyecto es libreria estandar.

CXX      ?= g++
CXXFLAGS := -std=c++17 -Wall -Wextra -Wpedantic -O2 -Iinclude
SANFLAGS := -fsanitize=address,undefined -g -O0
BUILD    := build

TEST_SRCS := $(wildcard tests/*.cpp)
TEST_BINS := $(patsubst tests/%.cpp,$(BUILD)/%,$(TEST_SRCS))
TEST_BINS_SAN := $(patsubst tests/%.cpp,$(BUILD)/%_san,$(TEST_SRCS))
HDRS := $(wildcard include/meshqual/*.hpp)

.PHONY: test test-sanitize report export-catalog repair-report clean

$(BUILD):
	mkdir -p $(BUILD)

# Build normal, optimizado -- compila y corre TODAS las suites en tests/.
test: $(BUILD) $(TEST_BINS)
	@for t in $(TEST_BINS); do echo "== $$t =="; ./$$t || exit 1; done

$(BUILD)/%: tests/%.cpp $(HDRS) | $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ $<

# Build con sanitizers -- correr esto cada vez que se toque la logica
# de conectividad o metricas, antes de confiar en el resultado.
test-sanitize: $(BUILD) $(TEST_BINS_SAN)
	@for t in $(TEST_BINS_SAN); do echo "== $$t =="; ./$$t || exit 1; done

$(BUILD)/%_san: tests/%.cpp $(HDRS) | $(BUILD)
	$(CXX) $(CXXFLAGS) $(SANFLAGS) -o $@ $<

# Reporte de consola de las 12 geometrias del catalogo (sin aserciones,
# solo para inspeccionar numeros rapido).
report: $(BUILD) tools/benchmark_report.cpp $(HDRS)
	$(CXX) $(CXXFLAGS) -o $(BUILD)/benchmark_report tools/benchmark_report.cpp
	./$(BUILD)/benchmark_report

# Exporta las 12 geometrias a vtk_output/*.vtk (abrir con ParaView/VisIt).
export-catalog: $(BUILD) tools/export_catalog.cpp $(HDRS)
	$(CXX) $(CXXFLAGS) -o $(BUILD)/export_catalog tools/export_catalog.cpp
	./$(BUILD)/export_catalog

# Tabla de consola: calidad antes/despues de suavizado Laplaciano sobre
# las 12 geometrias del catalogo.
repair-report: $(BUILD) tools/repair_report.cpp $(HDRS)
	$(CXX) $(CXXFLAGS) -o $(BUILD)/repair_report tools/repair_report.cpp
	./$(BUILD)/repair_report

clean:
	rm -rf $(BUILD) vtk_output
