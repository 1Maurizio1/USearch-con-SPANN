# USearch con SPANN

Proyecto del curso Estructuras de Datos Avanzadas de la Universidad Católica San Pablo. Reemplaza el índice HNSW que trae USearch por SPANN, el método de búsqueda aproximada de vecinos más cercanos de Microsoft (arXiv 2111.08566), escrito en C++.

El código parte de USearch, de Unum Cloud, y mantiene su licencia Apache 2.0.

## Contenido del repositorio

```
include/usearch/
    index.hpp            código original de USearch
    index_dense.hpp      índice denso de USearch, con las llamadas a SPANN agregadas
    index_plugins.hpp    código original de USearch
    index_spann.hpp      implementación de SPANN
benchmark_spann/
    src/benchmark.cpp    programa que mide indexado, recall y tiempo de consulta
    compilar.bat         compila sin CMake
    .vscode/             tareas para compilar y ejecutar desde VS Code
LICENSE                  licencia Apache 2.0
```

El código original con HNSW sigue disponible en la etiqueta `hnsw-baseline` de este mismo repositorio.

## Cómo funciona SPANN en esta implementación

1. Los vectores se agrupan con una k means jerárquica y balanceada. Cada grupo tiene como centroide uno de sus vectores reales.
2. Los centroides se guardan en memoria y se indexan con un árbol BKT y un grafo de vecindad RNG.
3. Cada vector se copia en las listas de varios centroides cercanos, hasta 8 copias, para no perder vecinos que quedan en el borde entre dos grupos.
4. Las listas de vectores se guardan en un archivo en disco llamado `listas.spann`, que se lee con un archivo mapeado a memoria de Windows. Los vectores originales se liberan de la RAM al terminar el indexado.
5. En una consulta se buscan los centroides más cercanos, se leen sus listas, se descartan las listas que están demasiado lejos y se devuelven los k mejores usando distancia euclidiana al cuadrado.

## Requisitos

Este código solo compila en Windows de 64 bits, porque usa el archivo mapeado a memoria de Windows.

1. Visual Studio 2022 o Build Tools con la carga de trabajo de desarrollo de escritorio con C++.
2. vcpkg con la biblioteca HDF5, que se usa para leer los datasets.
3. Visual Studio Code con la extensión C/C++ de Microsoft.
4. Un dataset en formato HDF5 de ANN Benchmarks, por ejemplo `sift-128-euclidean.hdf5` o `mnist-784-euclidean.hdf5`. Se descargan desde la página de ANN Benchmarks. Cada archivo trae los conjuntos `train`, `test` y `neighbors`.

Para instalar HDF5 con vcpkg se ejecuta una sola vez

```
vcpkg install hdf5:x64-windows
```

## Compilar y ejecutar desde VS Code

1. Abre VS Code y entra en File, Open Folder. Elige la carpeta `benchmark_spann`, no la raíz del repositorio. VS Code solo lee `.vscode` de la carpeta que abres.
2. Abre `compilar.bat` y cambia en la segunda línea la ruta de `VCPKG` por la carpeta `installed\x64-windows` de tu instalación de vcpkg.
3. Abre `src\benchmark.cpp` y cambia la ruta del dataset que aparece al inicio de `main`. También puedes dejarla como está y pasar la ruta como argumento al ejecutar el programa.
4. Presiona Ctrl+Shift+B para compilar. Debe terminar con el mensaje Compilacion terminada y crear `benchmark_spann.exe`.
5. Presiona Ctrl+F5 para ejecutar sin depurador. El botón de play o F5 también funciona, pero el depurador puede hacer más lentas las mediciones.

Si prefieres la terminal, abre una consola de desarrollador de Visual Studio dentro de `benchmark_spann` y ejecuta

```
compilar.bat
benchmark_spann.exe "C:\ruta\al\dataset.hdf5"
```

## Qué imprime el programa

Primero muestra el tiempo de indexado con los hilos disponibles y la memoria que ocupa el índice. Luego recorre 16, 32, 64, 128, 256 y 512 listas, que es la cantidad de centroides cercanos que se revisan en cada consulta, y para cada valor imprime el recall con k igual a 50 sobre 50 consultas, el tiempo de las 50 consultas y el tiempo por consulta. Cada tiempo es el promedio de 20 repeticiones.

El indexado usa varios hilos, así que el recall con pocas listas y el tiempo de indexado pueden variar un poco de una ejecución a otra.

## Archivos que se generan

La compilación y la ejecución crean `benchmark_spann.exe`, varias DLL copiadas desde vcpkg, la carpeta `build` y el archivo `listas.spann`, que pesa más de 300 MB con MNIST. Todos están en el `.gitignore` y no se suben al repositorio.

## Licencia y créditos

El proyecto se distribuye bajo la licencia Apache 2.0, igual que USearch. La base del código es USearch de Unum Cloud, en github.com/unum-cloud/usearch. El método implementado es SPANN, publicado por investigadores de Microsoft y disponible como arXiv 2111.08566.

Autor del trabajo sobre SPANN, Maurizio Daniel Luque Soto.
