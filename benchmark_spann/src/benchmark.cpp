#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <usearch/index_dense.hpp>

#include <hdf5.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <thread>
#include <vector>
#include <windows.h>
#include <psapi.h>
#include <iostream>
#pragma comment(lib, "psapi.lib")

using namespace unum::usearch;

static double memoriaMB() {
    PROCESS_MEMORY_COUNTERS contadores;
    GetProcessMemoryInfo(GetCurrentProcess(), &contadores, sizeof(contadores));
    return contadores.WorkingSetSize / 1048576.0;
}

template <typename T>
bool leer_dataset(const char* ruta, const char* nombre, hid_t tipo, std::vector<T>& datos, std::size_t& filas,
                  std::size_t& columnas) {
    hid_t archivo = H5Fopen(ruta, H5F_ACC_RDONLY, H5P_DEFAULT);
    if (archivo < 0)
        return false;
    hid_t dataset = H5Dopen2(archivo, nombre, H5P_DEFAULT);
    if (dataset < 0) {
        H5Fclose(archivo);
        return false;
    }
    hid_t espacio = H5Dget_space(dataset);
    hsize_t dims[2] = {0, 0};
    H5Sget_simple_extent_dims(espacio, dims, nullptr);
    filas = static_cast<std::size_t>(dims[0]);
    columnas = static_cast<std::size_t>(dims[1]);
    datos.resize(filas * columnas);
    herr_t estado = H5Dread(dataset, tipo, H5S_ALL, H5S_ALL, H5P_DEFAULT, datos.data());
    H5Sclose(espacio);
    H5Dclose(dataset);
    H5Fclose(archivo);
    return estado >= 0;
}

int main(int argc, char** argv) {
    const char* ruta = (argc >= 2)
        ? argv[1]
        : "D:/UCSP/Octavo Semestre/Estructura de Datos Avanzadas/Proyecto/datasets/mnist-784-euclidean.hdf5";
    const std::size_t k = 50;
    const std::size_t cuantas = 50;
    const std::size_t repeticiones = 20;

    std::vector<float> train, test;
    std::vector<int> vecinos;
    std::size_t n = 0, dims = 0, nq = 0, dimsQ = 0, filasGt = 0, colsGt = 0;
    if (!leer_dataset(ruta, "train", H5T_NATIVE_FLOAT, train, n, dims) ||
        !leer_dataset(ruta, "test", H5T_NATIVE_FLOAT, test, nq, dimsQ) ||
        !leer_dataset(ruta, "neighbors", H5T_NATIVE_INT, vecinos, filasGt, colsGt)) {
        std::printf("No se pudo leer el archivo %s\n", ruta);
        return 1;
    }
    if (colsGt < k || nq < cuantas) {
        std::printf("El dataset no tiene suficientes vecinos o consultas\n");
        return 1;
    }

    std::vector<std::size_t> elegidas(cuantas);
    for (std::size_t i = 0; i < cuantas; ++i)
        elegidas[i] = i * (nq / cuantas);

    std::printf("\nMedicion SPANN\n");
    std::printf("Dataset: %s\n", ruta);
    std::printf("%zu vectores, %zu dimensiones, %zu consultas elegidas, k = %zu\n", n, dims, cuantas, k);

    double memoriaAntes = memoriaMB();

    unsigned hilos = (std::max)(1u, std::thread::hardware_concurrency());
    metric_punned_t metrica(dims, metric_kind_t::l2sq_k, scalar_kind_t::f32_k);
    index_dense_t indice = index_dense_t::make(metrica);
    indice.reserve(index_limits_t(n, hilos));

    auto inicioIndexado = std::chrono::steady_clock::now();
    std::vector<std::thread> trabajadores;
    for (unsigned h = 0; h < hilos; ++h) {
        trabajadores.emplace_back([&, h]() {
            for (std::size_t i = h; i < n; i += hilos)
                indice.add(static_cast<index_dense_t::vector_key_t>(i), train.data() + i * dims);
        });
    }
    for (auto& t : trabajadores)
        t.join();
    indice.construirSpann();
    indice.liberarVectoresSpann();
    auto finIndexado = std::chrono::steady_clock::now();
    double segundosIndexado = std::chrono::duration<double>(finIndexado - inicioIndexado).count();

    std::printf("\nTiempo de indexado: %.2f s con %u hilos\n", segundosIndexado, hilos);
    std::printf("Memoria del indice: %.0f MB\n\n", memoriaMB() - memoriaAntes);

    indice.cambiarEpsilonPoda(99.0);
    std::size_t valores[] = {16, 32, 64, 128, 256, 512};
    std::printf("listas   recall@50   ms por 50 consultas   ms por consulta\n");

    std::size_t sumidero = 0;
    for (std::size_t listas : valores) {
        indice.change_expansion_search(listas);

        double sumaRecall = 0;
        for (std::size_t q : elegidas) {
            auto encontrados = indice.search(test.data() + q * dims, k);
            std::size_t aciertos = 0;
            for (std::size_t r = 0; r < encontrados.size(); ++r)
                for (std::size_t j = 0; j < k; ++j)
                    if (static_cast<int>(encontrados[r].member.key) == vecinos[q * colsGt + j])
                        ++aciertos;
            sumaRecall += static_cast<double>(aciertos) / k;
        }

        double sumaMs = 0;
        for (std::size_t rep = 0; rep < repeticiones; ++rep) {
            auto inicio = std::chrono::steady_clock::now();
            for (std::size_t q : elegidas)
                sumidero += indice.search(test.data() + q * dims, k).size();
            auto fin = std::chrono::steady_clock::now();
            sumaMs += std::chrono::duration<double, std::milli>(fin - inicio).count();
        }
        double promedioMs = sumaMs / repeticiones;
        std::printf("%6zu   %.4f      %.3f                %.4f\n", listas, sumaRecall / cuantas, promedioMs,
                    promedioMs / cuantas);
    }

    if (sumidero == 0)
        std::printf("sin resultados\n");

    std::size_t consulta = 0;
    std::size_t listas = 0;
    std::printf("\nIngrese consulta (0 a %zu) y listas, o una letra para salir\n", nq - 1);
    while (std::cin >> consulta >> listas) {
        if (consulta >= nq) {
            std::printf("Consulta fuera de rango\n");
            continue;
        }
        indice.change_expansion_search(listas);
        auto inicio = std::chrono::steady_clock::now();
        auto encontrados = indice.search(test.data() + consulta * dims, k);
        auto fin = std::chrono::steady_clock::now();

        std::size_t aciertos = 0;
        for (std::size_t r = 0; r < encontrados.size(); ++r) {
            std::size_t clave = static_cast<std::size_t>(encontrados[r].member.key);
            std::printf("%2zu) id %zu  distancia %.1f\n", r + 1, clave, static_cast<double>(encontrados[r].distance));
            for (std::size_t j = 0; j < k; ++j)
                if (static_cast<int>(clave) == vecinos[consulta * colsGt + j])
                    ++aciertos;
        }
        std::printf("recall %.4f en %.4f ms\n", static_cast<double>(aciertos) / k,
                    std::chrono::duration<double, std::milli>(fin - inicio).count());
    }
        
    return 0;
}
