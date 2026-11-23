#pragma once

#include <usearch/index.hpp>
#include <vector>
#include <atomic>
#include <algorithm>
#include <utility>
#include <cstdio>
#include <queue>
#include <functional>
#include <chrono>
#include <cstring>
#include <thread>
#include <immintrin.h>
#include <cstdint>
#include <windows.h>

namespace unum {
namespace usearch {

template <typename distance_at = default_distance_t, typename key_at = default_key_t, typename compressed_slot_at = default_slot_t, typename dynamic_allocator_at = std::allocator<byte_t>, typename tape_allocator_at = dynamic_allocator_at>      

class index_spann_gt {

  public:
    using distance_t = distance_at;
    using vector_key_t = key_at;
    using key_t = vector_key_t;
    using compressed_slot_t = compressed_slot_at;
    using dynamic_allocator_t = dynamic_allocator_at;
    using tape_allocator_t = tape_allocator_at;

    using member_cref_t = member_cref_gt<vector_key_t>;
    using member_ref_t = member_ref_gt<vector_key_t>;

        struct add_result_t {

        error_t error{};
        std::size_t new_size{};
        std::size_t visited_members{};
        std::size_t computed_distances{};
        std::size_t computed_distances_in_refines{};
        std::size_t computed_distances_in_reverse_refines{};
        compressed_slot_t slot{};

        explicit operator bool() const noexcept { return !error; }

        add_result_t failed(error_t message) noexcept {
            error = std::move(message);
            return std::move(*this);
        }
    };

    struct match_t {

        member_cref_t member;
        distance_t distance;

        inline match_t() noexcept : member({nullptr, 0}), distance((std::numeric_limits<distance_t>::max)()) {}

        inline match_t(member_cref_t member, distance_t distance) noexcept : member(member), distance(distance) {}

        inline match_t(match_t&& other) noexcept : member({other.member.key.ptr(), other.member.slot}), distance(other.distance) {}

        inline match_t(match_t const& other) noexcept : member({other.member.key.ptr(), other.member.slot}), distance(other.distance) {}

        inline match_t& operator=(match_t const& other) noexcept {
            member.key.reset(other.member.key.ptr());
            member.slot = other.member.slot;
            distance = other.distance;
            return *this;
        }

        inline match_t& operator=(match_t&& other) noexcept {
            member.key.reset(other.member.key.ptr());
            member.slot = other.member.slot;
            distance = other.distance;
            return *this;
        }
    };

    struct cluster_result_t {
      
        error_t error{};
        std::size_t visited_members{};
        std::size_t computed_distances{};
        match_t cluster{};

        explicit operator bool() const noexcept { return !error; }

        cluster_result_t failed(error_t message) noexcept {
            error = std::move(message);
            return std::move(*this);
        }
    };

    struct stats_t {

        std::size_t nodes{};
        std::size_t edges{};
        std::size_t max_edges{};
        std::size_t allocated_bytes{};
    };

    template <typename ref_at, typename index_at> class IteradorMiembro {

        using ref_t = ref_at;
        using index_t = index_at;

        friend class index_spann_gt;
        IteradorMiembro() noexcept {}
        IteradorMiembro(index_t* indice, compressed_slot_t slot) noexcept : indice_(indice), slot_(slot) {}

        index_t* indice_{};
        compressed_slot_t slot_{};

      public:
        using iterator_category = std::random_access_iterator_tag;
        using value_type = ref_t;
        using difference_type = std::ptrdiff_t;
        using pointer = void;
        using reference = ref_t;

        reference operator*() const noexcept {
            vector_key_t const* direccionClave = &indice_->claves_[slot_];
            return ref_t{reinterpret_cast<byte_t*>(const_cast<vector_key_t*>(direccionClave)), slot_};
        }
        vector_key_t key() const noexcept { return indice_->claves_[slot_]; }

        friend inline compressed_slot_t get_slot(IteradorMiembro const& it) noexcept { return it.slot_; }
        friend inline vector_key_t get_key(IteradorMiembro const& it) noexcept { return it.key(); }

        IteradorMiembro operator++(int) noexcept { IteradorMiembro anterior(indice_, slot_); ++(*this); return anterior; }
        IteradorMiembro operator--(int) noexcept { IteradorMiembro anterior(indice_, slot_); --(*this); return anterior; }

        IteradorMiembro operator+(difference_type d) noexcept { return IteradorMiembro(indice_, static_cast<compressed_slot_t>(static_cast<std::size_t>(slot_) + d)); }
        IteradorMiembro operator-(difference_type d) noexcept { return IteradorMiembro(indice_, static_cast<compressed_slot_t>(static_cast<std::size_t>(slot_) - d)); }
        
        IteradorMiembro& operator++() noexcept { slot_ = static_cast<compressed_slot_t>(static_cast<std::size_t>(slot_) + 1); return *this; }
        IteradorMiembro& operator--() noexcept { slot_ = static_cast<compressed_slot_t>(static_cast<std::size_t>(slot_) - 1); return *this; }
        
        IteradorMiembro& operator+=(difference_type d) noexcept { slot_ = static_cast<compressed_slot_t>(static_cast<std::size_t>(slot_) + d); return *this; }
        IteradorMiembro& operator-=(difference_type d) noexcept { slot_ = static_cast<compressed_slot_t>(static_cast<std::size_t>(slot_) - d); return *this; }
        
        bool operator==(IteradorMiembro const& otro) const noexcept { return indice_ == otro.indice_ && slot_ == otro.slot_; }
        bool operator!=(IteradorMiembro const& otro) const noexcept { return indice_ != otro.indice_ || slot_ != otro.slot_; }
    };

    using member_iterator_t = IteradorMiembro<member_ref_t, index_spann_gt>;
    using member_citerator_t = IteradorMiembro<member_cref_t, index_spann_gt const>;

    member_citerator_t cbegin() const noexcept { return member_citerator_t(this, 0); }
    member_citerator_t cend() const noexcept {
        return member_citerator_t(this, static_cast<compressed_slot_t>(cantidad_.load()));
    }
    member_iterator_t begin() noexcept { return member_iterator_t(this, 0); }
    member_iterator_t end() noexcept { return member_iterator_t(this, static_cast<compressed_slot_t>(cantidad_.load())); }
    
    class neighbors_view_t {};

    class search_result_t {
        std::vector<vector_key_t> claves_;
        std::vector<compressed_slot_t> slots_;
        std::vector<distance_t> distancias_;

      public:
        std::size_t count{};
        std::size_t visited_members{};
        std::size_t computed_distances{};
        error_t error{};

        inline search_result_t() noexcept {}
        inline search_result_t(search_result_t&&) = default;
        inline search_result_t& operator=(search_result_t&&) = default;

        explicit operator bool() const noexcept { return !error; }
        search_result_t failed(error_t message) noexcept {
            error = std::move(message);
            return std::move(*this);
        }

        void agregar(vector_key_t clave, compressed_slot_t slot, distance_t distancia) {
            claves_.push_back(clave);
            slots_.push_back(slot);
            distancias_.push_back(distancia);
            count = claves_.size();
        }

        inline operator std::size_t() const noexcept { return count; }
        inline std::size_t size() const noexcept { return count; }
        inline bool empty() const noexcept { return !count; }
        inline match_t operator[](std::size_t i) const noexcept { return at(i); }
        inline match_t front() const noexcept { return at(0); }
        inline match_t back() const noexcept { return at(count - 1); }

        inline bool contains(vector_key_t clave) const noexcept {
            for (std::size_t i = 0; i != count; ++i)
                if (claves_[i] == clave)
                    return true;
            return false;
        }

        inline match_t at(std::size_t i) const noexcept {
            vector_key_t const* direccionClave = &claves_[i];
            byte_t* direccion = reinterpret_cast<byte_t*>(const_cast<vector_key_t*>(direccionClave));
            return {member_cref_t{direccion, slots_[i]}, distancias_[i]};
        }
    };
    
    explicit index_spann_gt(index_config_t configuracion = {}) noexcept : configuracion_(configuracion) {}

    std::size_t size() const noexcept { return cantidad_.load(); }
    std::size_t capacity() const noexcept { return capacidad_; }
    index_limits_t const& limits() const noexcept { return limites_; }

    bool reserve(index_limits_t limites) {
        limites_ = limites;
        capacidad_ = limites.members;
        claves_.resize(capacidad_);
        return true;
    }

    member_iterator_t iterator_at(compressed_slot_t slot) noexcept { return member_iterator_t(this, slot); }

    template <typename value_at, typename metric_at, typename callback_at = dummy_callback_t, typename prefetch_at = dummy_prefetch_t> add_result_t add(vector_key_t clave, value_at&& valor, metric_at&& metrica, index_update_config_t configuracion = {}, callback_at&& alTerminar = callback_at{}, prefetch_at&& prefetch = prefetch_at{}) {
        
        add_result_t resultado;
        std::size_t slot = cantidad_.fetch_add(1);
        
        if (slot >= capacidad_) {
            cantidad_.fetch_sub(1);
            return resultado.failed("Reserve capacity ahead of insertions!");
        }

        claves_[slot] = clave;
        resultado.slot = static_cast<compressed_slot_t>(slot);
        resultado.new_size = cantidad_.load();
        alTerminar(member_ref_t{reinterpret_cast<byte_t*>(&claves_[slot]), slot});
        return resultado;
    }

    template <typename value_at, typename metric_at, typename callback_at = dummy_callback_t, typename prefetch_at = dummy_prefetch_t>
    add_result_t update(member_iterator_t iterador, vector_key_t clave, value_at&& valor, metric_at&& metrica, index_update_config_t configuracion = {}, callback_at&& alTerminar = callback_at{}, prefetch_at&& prefetch = prefetch_at{}) {
        return add_result_t{}.failed("update todavia no esta implementado en SPANN");
    }

    template <typename value_at, typename metric_at, typename predicate_at = dummy_predicate_t, typename prefetch_at = dummy_prefetch_t>
    search_result_t search(value_at&& consulta, std::size_t cuantos, metric_at&& metrica, index_search_config_t configuracion = {}, predicate_at&& predicado = predicate_at{}, prefetch_at&& prefetch = prefetch_at{}) const noexcept {

        if (grupos_.empty() || configuracion.exact)
            return busquedaExacta(consulta, cuantos, metrica, predicado);
            
        return busquedaPorListas(consulta, cuantos, metrica, predicado, configuracion.expansion);
    }
  
    void cambiarEpsilonPoda(double epsilon) noexcept { epsilonPoda_ = epsilon; }

    template <typename metric_at>
    void construir(metric_at&& metrica, std::size_t dimensiones) {
        dimensiones_ = dimensiones;
        std::printf("Construyendo SPANN: %zu vectores de %zu dimensiones\n", cantidad_.load(), dimensiones);
        
        std::vector<std::size_t> todos(cantidad_.load());
        for (std::size_t i = 0; i != todos.size(); ++i)
            todos[i] = i;

        std::vector<std::vector<std::size_t>> grupos;
        agruparJerarquico(metrica, todos, 10, 100, 5, grupos, 2.0);

        std::size_t menor = grupos[0].size();
        std::size_t mayor = grupos[0].size();
        for (std::size_t g = 0; g != grupos.size(); ++g) {
            menor = (std::min)(menor, grupos[g].size());
            mayor = (std::max)(mayor, grupos[g].size());
        }
        std::printf("Grupos finales: %zu, tamano minimo %zu, maximo %zu, promedio %.1f\n", grupos.size(), menor, mayor,
                    (double)todos.size() / grupos.size());

        grupos_ = std::move(grupos);
        elegirCentroides(metrica);
        std::printf("Centroides elegidos: %zu\n", centroides_.size() / dimensiones_);
        construirBkt();
        revisarBkt();
        construirGrafo();
        construirReplicas(metrica);
        construirListas(metrica);
        guardarListas("listas.spann");
        std::printf("Listas guardadas en disco, entradas distintas al releer: %zu\n", verificarListas("listas.spann"));
        
        if (abrirListas("listas.spann")) {
            std::vector<std::size_t>().swap(listasSlots_);
            std::vector<float>().swap(listasDatos_);
        }
        
        std::size_t malos = 0;
        for (std::size_t g = 0; g != grupos_.size(); ++g) {
            bool esta = false;
            for (std::size_t i = 0; i != grupos_[g].size() && !esta; ++i)
                esta = distanciaCuadrada(vectorEn(metrica, grupos_[g][i]), centroides_.data() + g * dimensiones_, dimensiones_) == 0.0f;
            if (!esta)
                ++malos;
        }
        std::printf("Centroides que no son un vector de su grupo: %zu\n", malos);
    }

    private:
    template <typename metric_at>
    float const* vectorEn(metric_at&& metrica, std::size_t slot) const noexcept {
        vector_key_t const* direccionClave = &claves_[slot];
        member_cref_t miembro{reinterpret_cast<byte_t*>(const_cast<vector_key_t*>(direccionClave)), slot};
        return reinterpret_cast<float const*>(metrica.v(miembro));
    }
    
    static float distanciaCuadrada(float const* a, float const* b, std::size_t dimensiones) noexcept {
        return distanciaAvx(a, b, dimensiones);
    }

    // Agrupa los vectores indicados en k grupos con el algoritmo de Lloyd.
    // Con factorBalance > 0 se aplica el termino de balanceo: a partir de la segunda vuelta, cada vector paga un
    // costo extra por unirse a un grupo que ya tiene muchos vectores.
    // Deja los promedios en centros (k * dimensiones_ valores) y el grupo de cada vector en etiquetas.
    template <typename metric_at>
    void kMeans(metric_at&& metrica, std::vector<std::size_t> const& slots, std::size_t k, std::size_t iteraciones,
                std::vector<float>& centros, std::vector<std::size_t>& etiquetas, double factorBalance = 0.0) const {
        std::size_t total = slots.size();
        if (k > total)
            k = total;
        centros.assign(k * dimensiones_, 0.0f);
        etiquetas.assign(total, 0);

        // Centros iniciales: k vectores repartidos de forma pareja entre los indicados.
        for (std::size_t g = 0; g != k; ++g) {
            float const* vector = vectorEn(metrica, slots[g * total / k]);
            for (std::size_t d = 0; d != dimensiones_; ++d)
                centros[g * dimensiones_ + d] = vector[d];
        }

        std::vector<float> sumas(k * dimensiones_);
        std::vector<std::size_t> cuentas(k);
        double distanciaPromedio = 0;
        for (std::size_t vuelta = 0; vuelta != iteraciones; ++vuelta) {
            // Asignar cada vector al centro mas cercano, sumando la penalizacion por el tamano actual del grupo.
            double penalizacion = 0;
            if (vuelta > 0 && factorBalance > 0)
                penalizacion = factorBalance * distanciaPromedio / ((double)total / k);
            std::fill(cuentas.begin(), cuentas.end(), 0);
            double sumaDistancias = 0;
            for (std::size_t i = 0; i != total; ++i) {
                float const* vector = vectorEn(metrica, slots[i]);
                std::size_t mejor = 0;
                double mejorCosto = distanciaCuadrada(vector, centros.data(), dimensiones_) + penalizacion * cuentas[0];
                for (std::size_t g = 1; g != k; ++g) {
                    double costo = distanciaCuadrada(vector, centros.data() + g * dimensiones_, dimensiones_) +
                                   penalizacion * cuentas[g];
                    if (costo < mejorCosto) {
                        mejorCosto = costo;
                        mejor = g;
                    }
                }
                etiquetas[i] = mejor;
                ++cuentas[mejor];
                sumaDistancias += distanciaCuadrada(vector, centros.data() + mejor * dimensiones_, dimensiones_);
            }
            distanciaPromedio = sumaDistancias / total;

            // Recalcular cada centro como el promedio de sus vectores.
            std::fill(sumas.begin(), sumas.end(), 0.0f);
            std::fill(cuentas.begin(), cuentas.end(), 0);
            for (std::size_t i = 0; i != total; ++i) {
                float const* vector = vectorEn(metrica, slots[i]);
                std::size_t g = etiquetas[i];
                ++cuentas[g];
                for (std::size_t d = 0; d != dimensiones_; ++d)
                    sumas[g * dimensiones_ + d] += vector[d];
            }
            for (std::size_t g = 0; g != k; ++g) {
                if (cuentas[g] == 0)
                    continue; // grupo vacio: se conserva el centro anterior
                for (std::size_t d = 0; d != dimensiones_; ++d)
                    centros[g * dimensiones_ + d] = sumas[g * dimensiones_ + d] / cuentas[g];
            }
        }
    }

    // Divide los vectores indicados en grupos pequenos: aplica k-means y repite dentro de cada grupo
    // hasta que cada uno tiene como maximo "limite" vectores.
    template <typename metric_at>
    void agruparJerarquico(metric_at&& metrica, std::vector<std::size_t> const& slots, std::size_t k,
                           std::size_t limite, std::size_t iteraciones,
                           std::vector<std::vector<std::size_t>>& grupos, double factorBalance = 0.0) const {
        if (slots.size() <= limite) {
            grupos.push_back(slots);
            return;
        }

        // Numero de grupos de este nivel: los necesarios para que cada uno quede cerca del limite, hasta k como maximo.
        std::size_t gruposNivel = (slots.size() + limite - 1) / limite;
        if (gruposNivel > k)
            gruposNivel = k;
        if (gruposNivel < 2)
            gruposNivel = 2;

        std::vector<float> centros;
        std::vector<std::size_t> etiquetas;
        kMeans(metrica, slots, gruposNivel, iteraciones, centros, etiquetas, factorBalance);

        std::vector<std::vector<std::size_t>> partes(gruposNivel);
        for (std::size_t i = 0; i != slots.size(); ++i)
            partes[etiquetas[i]].push_back(slots[i]);

        for (std::size_t p = 0; p != gruposNivel; ++p) {
            if (partes[p].empty())
                continue;
            // Si todo cayo en un solo grupo no se puede seguir dividiendo (por ejemplo, vectores repetidos).
            if (partes[p].size() == slots.size()) {
                grupos.push_back(partes[p]);
                continue;
            }
            agruparJerarquico(metrica, partes[p], k, limite, iteraciones, grupos, factorBalance);
        }
    }

    // Para cada grupo, calcula el promedio de sus vectores y elige como centroide el vector real del grupo
    // que queda mas cerca de ese promedio. Guarda una copia de cada centroide en centroides_.
    template <typename metric_at>
    void elegirCentroides(metric_at&& metrica) {
        centroides_.assign(grupos_.size() * dimensiones_, 0.0f);
        std::vector<float> promedio(dimensiones_);

        for (std::size_t g = 0; g != grupos_.size(); ++g) {
            std::fill(promedio.begin(), promedio.end(), 0.0f);
            for (std::size_t i = 0; i != grupos_[g].size(); ++i) {
                float const* vector = vectorEn(metrica, grupos_[g][i]);
                for (std::size_t d = 0; d != dimensiones_; ++d)
                    promedio[d] += vector[d];
            }

            for (std::size_t d = 0; d != dimensiones_; ++d)
                promedio[d] /= grupos_[g].size();

            std::size_t mejor = grupos_[g][0];
            float mejorDistancia = distanciaCuadrada(vectorEn(metrica, mejor), promedio.data(), dimensiones_);

            for (std::size_t i = 1; i != grupos_[g].size(); ++i) {
                float distancia = distanciaCuadrada(vectorEn(metrica, grupos_[g][i]), promedio.data(), dimensiones_);
                if (distancia < mejorDistancia) {
                    mejorDistancia = distancia;
                    mejor = grupos_[g][i];
                }
            }

            float const* elegido = vectorEn(metrica, mejor);
            for (std::size_t d = 0; d != dimensiones_; ++d)
                centroides_[g * dimensiones_ + d] = elegido[d];
        }
    }

    template <typename value_at, typename metric_at, typename predicate_at>
    search_result_t busquedaExacta(value_at&& consulta, std::size_t cuantos, metric_at&& metrica, predicate_at&& predicado) const {
        search_result_t resultado;
        std::size_t total = cantidad_.load();

        std::vector<std::pair<distance_t, std::size_t>> candidatos;
        candidatos.reserve(total);

        for (std::size_t slot = 0; slot != total; ++slot) {
            vector_key_t const* direccionClave = &claves_[slot];
            member_cref_t miembro{reinterpret_cast<byte_t*>(const_cast<vector_key_t*>(direccionClave)), slot};

            if (!predicado(miembro))
                continue;
            candidatos.push_back({metrica(consulta, miembro), slot});
        }

        std::size_t cuantosDevolver = (std::min)(cuantos, candidatos.size());
        std::partial_sort(candidatos.begin(), candidatos.begin() + cuantosDevolver, candidatos.end());

        for (std::size_t i = 0; i != cuantosDevolver; ++i) {
            std::size_t slot = candidatos[i].second;
            resultado.agregar(claves_[slot], static_cast<compressed_slot_t>(slot), candidatos[i].first);
        }

        return resultado;
    }

    template <typename value_at, typename metric_at, typename predicate_at>
    search_result_t busquedaPorListas(value_at&& consulta, std::size_t cuantos, metric_at&& metrica, predicate_at&& predicado, std::size_t listasABuscar) const {
        search_result_t resultado;
        float const* vectorConsulta = reinterpret_cast<float const*>(consulta);

        std::size_t listas = (std::min)((std::max)(listasABuscar, std::size_t(1)), grupos_.size());
        std::vector<std::pair<float, std::size_t>> centroidesCercanos;
        buscarEnGrafo(vectorConsulta, listas, (std::max)(std::size_t(512), listas * 4), centroidesCercanos);

        std::size_t capacidad = cuantos * maxReplicas;
        std::priority_queue<std::pair<distance_t, std::size_t>> mejores;
        byte_t const* bytesConsulta = reinterpret_cast<byte_t const*>(vectorConsulta);
        double limitePoda = centroidesCercanos.empty() ? 0.0 : (1.0 + epsilonPoda_) * centroidesCercanos[0].first;

        for (std::size_t l = 0; l != centroidesCercanos.size(); ++l) {
            if (centroidesCercanos[l].first > limitePoda)
                break;

            std::size_t grupo = centroidesCercanos[l].second;
            for (std::size_t i = listasInicio_[grupo]; i != listasInicio_[grupo + 1]; ++i) {
                unsigned char const* entrada = listasMapa_ + i * tamanoEntrada_;
                float const* vectorLista = reinterpret_cast<float const*>(entrada + sizeof(std::uint32_t));
                distance_t distancia = distanciaAvx(vectorConsulta, vectorLista, dimensiones_);
                
                if (mejores.size() >= capacidad && distancia >= mejores.top().first)
                    continue;

                std::uint32_t slot32 = 0;
                std::memcpy(&slot32, entrada, sizeof(slot32));
                std::size_t slot = slot32;;
                vector_key_t const* direccionClave = &claves_[slot];
                member_cref_t miembro{reinterpret_cast<byte_t*>(const_cast<vector_key_t*>(direccionClave)), slot};
                if (!predicado(miembro))
                    continue;

                mejores.push({distancia, slot});
                if (mejores.size() > capacidad)
                    mejores.pop();
            }
        }

        std::vector<std::pair<distance_t, std::size_t>> candidatos(mejores.size());
        for (std::size_t i = candidatos.size(); i != 0; --i) {
            candidatos[i - 1] = mejores.top();
            mejores.pop();
        }

        std::size_t agregados = 0;
        for (std::size_t i = 0; i != candidatos.size() && agregados != cuantos; ++i) {
            std::size_t slot = candidatos[i].second;
            if (i > 0 && slot == candidatos[i - 1].second)
                continue;
            resultado.agregar(claves_[slot], static_cast<compressed_slot_t>(slot), candidatos[i].first);
            ++agregados;
        }
        return resultado;
    }
    
    struct VistaCentroides {
        float const* datos;
        std::size_t dimensiones;

        byte_t const* v(member_cref_t m) const noexcept {
            return reinterpret_cast<byte_t const*>(datos + m.slot * dimensiones);
        }
    };

    struct NodoBkt {
        std::size_t centroide;
        std::size_t inicioHijos;
        std::size_t finHijos;
    };

    static constexpr std::size_t ramasBkt = 32;
    static constexpr std::size_t hojaBkt = 8;

    void construirBkt() {
        VistaCentroides vista{centroides_.data(), dimensiones_};
        std::vector<std::size_t> puntos(grupos_.size());
        for (std::size_t i = 0; i != puntos.size(); ++i)
            puntos[i] = i;
        nodosBkt_.clear();
        nodosBkt_.reserve(puntos.size());
        dividirBkt(vista, puntos, raizInicio_, raizFin_);
    }

    template <typename vista_at>
    void dividirBkt(vista_at& vista, std::vector<std::size_t> const& puntos, std::size_t& inicio, std::size_t& fin) {
        std::vector<std::size_t> etiquetas;
        std::vector<float> centros;
        std::vector<std::vector<std::size_t>> partes;
        std::size_t k = 0;
        bool dividir = puntos.size() > hojaBkt;
        if (dividir) {
            k = (std::min)(ramasBkt, puntos.size());
            kMeans(vista, puntos, k, 5, centros, etiquetas, 2.0);
            partes.resize(k);
            for (std::size_t i = 0; i != puntos.size(); ++i)
                partes[etiquetas[i]].push_back(puntos[i]);
            for (std::size_t p = 0; p != k; ++p)
                if (partes[p].size() == puntos.size())
                    dividir = false;
        }

        if (!dividir) {
            inicio = nodosBkt_.size();
            for (std::size_t i = 0; i != puntos.size(); ++i)
                nodosBkt_.push_back({puntos[i], 0, 0});
            fin = nodosBkt_.size();
            return;
        }

        std::size_t noVacias = 0;
        for (std::size_t p = 0; p != k; ++p)
            if (!partes[p].empty())
                ++noVacias;
        inicio = nodosBkt_.size();
        nodosBkt_.resize(inicio + noVacias);
        fin = nodosBkt_.size();

        std::size_t siguiente = inicio;
        for (std::size_t p = 0; p != k; ++p) {
            if (partes[p].empty())
                continue;
            std::size_t mejor = 0;
            float mejorDistancia = distanciaCuadrada(vectorEn(vista, partes[p][0]), centros.data() + p * dimensiones_, dimensiones_);
            for (std::size_t i = 1; i != partes[p].size(); ++i) {
                float distancia = distanciaCuadrada(vectorEn(vista, partes[p][i]), centros.data() + p * dimensiones_, dimensiones_);
                if (distancia < mejorDistancia) {
                    mejorDistancia = distancia;
                    mejor = i;
                }
            }
            std::size_t centro = partes[p][mejor];
            partes[p].erase(partes[p].begin() + mejor);

            std::size_t hijosInicio = 0;
            std::size_t hijosFin = 0;
            dividirBkt(vista, partes[p], hijosInicio, hijosFin);
            nodosBkt_[siguiente] = {centro, hijosInicio, hijosFin};
            ++siguiente;
        }
    }

    void revisarBkt() const {
        std::vector<char> vistos(grupos_.size(), 0);
        std::vector<std::pair<std::size_t, std::size_t>> pila;
        for (std::size_t n = raizInicio_; n != raizFin_; ++n)
            pila.push_back({n, 1});
        std::size_t alcanzados = 0;
        std::size_t repetidos = 0;
        std::size_t profundidad = 0;
        while (!pila.empty()) {
            std::pair<std::size_t, std::size_t> actual = pila.back();
            pila.pop_back();
            NodoBkt const& nodo = nodosBkt_[actual.first];
            if (vistos[nodo.centroide])
                ++repetidos;
            else {
                vistos[nodo.centroide] = 1;
                ++alcanzados;
            }
            profundidad = (std::max)(profundidad, actual.second);
            for (std::size_t h = nodo.inicioHijos; h != nodo.finHijos; ++h)
                pila.push_back({h, actual.second + 1});
        }
        std::printf("Arbol BKT: %zu nodos, %zu en la raiz, profundidad %zu, repetidos %zu\n", alcanzados,
                    raizFin_ - raizInicio_, profundidad, repetidos);
    }

    void buscarEnBkt(float const* consulta, std::size_t cuantos, std::size_t maxRevisar, std::vector<std::pair<float, std::size_t>>& salida) const {
        std::priority_queue<std::pair<float, std::size_t>, std::vector<std::pair<float, std::size_t>>, std::greater<std::pair<float, std::size_t>>> cola;
        salida.clear();
        
        for (std::size_t n = raizInicio_; n != raizFin_; ++n)
            cola.push({distanciaCuadrada(consulta, centroides_.data() + nodosBkt_[n].centroide * dimensiones_, dimensiones_), n});

        std::size_t revisados = 0;
        while (!cola.empty() && revisados < maxRevisar) {
            std::pair<float, std::size_t> actual = cola.top();
            cola.pop();
            NodoBkt const& nodo = nodosBkt_[actual.second];
            salida.push_back({actual.first, nodo.centroide});
            ++revisados;
            for (std::size_t h = nodo.inicioHijos; h != nodo.finHijos; ++h)
                cola.push({distanciaCuadrada(consulta, centroides_.data() + nodosBkt_[h].centroide * dimensiones_, dimensiones_), h});
        }

        std::size_t devolver = (std::min)(cuantos, salida.size());
        std::partial_sort(salida.begin(), salida.begin() + devolver, salida.end());
        salida.resize(devolver);
    }

    template <typename metric_at>
    void probarBkt(metric_at&& metrica) const {
        std::size_t consultas = 200;
        std::size_t cuantos = 64;
        std::size_t total = cantidad_.load();
        std::size_t valores[] = {256, 1024, 4096};
        for (std::size_t maxRevisar : valores) {
            std::size_t aciertos = 0;
            double segundosBkt = 0;
            double segundosLineal = 0;
            for (std::size_t q = 0; q != consultas; ++q) {
                float const* consulta = vectorEn(metrica, q * (total / consultas));

                auto inicioLineal = std::chrono::steady_clock::now();
                std::vector<std::pair<float, std::size_t>> exactos(grupos_.size());
                for (std::size_t g = 0; g != grupos_.size(); ++g)
                    exactos[g] = {distanciaCuadrada(consulta, centroides_.data() + g * dimensiones_, dimensiones_), g};
                std::partial_sort(exactos.begin(), exactos.begin() + cuantos, exactos.end());
                segundosLineal += std::chrono::duration<double>(std::chrono::steady_clock::now() - inicioLineal).count();

                auto inicioBkt = std::chrono::steady_clock::now();
                std::vector<std::pair<float, std::size_t>> hallados;
                buscarEnBkt(consulta, cuantos, maxRevisar, hallados);
                segundosBkt += std::chrono::duration<double>(std::chrono::steady_clock::now() - inicioBkt).count();

                for (std::size_t i = 0; i != cuantos; ++i)
                    for (std::size_t j = 0; j != hallados.size(); ++j)
                        if (exactos[i].second == hallados[j].second) {
                            ++aciertos;
                            break;
                        }
            }
            std::printf("BKT revisando %zu nodos: acierta %.3f de los %zu centroides mas cercanos, %.0f us por consulta (lineal %.0f us)\n",
                        maxRevisar, (double)aciertos / (consultas * cuantos), cuantos, segundosBkt / consultas * 1e6,
                        segundosLineal / consultas * 1e6);
        }
    }
    
    static constexpr std::size_t gradoGrafo = 32;
    static constexpr std::size_t candidatosGrafo = 128;
    static constexpr std::size_t maxReplicas = 8;

    void construirGrafo() {
        std::size_t cantidad = grupos_.size();
        grafo_.assign(cantidad, {});
        std::vector<std::pair<float, std::size_t>> candidatos;
        for (std::size_t g = 0; g != cantidad; ++g) {
            float const* punto = centroides_.data() + g * dimensiones_;
            buscarEnBkt(punto, candidatosGrafo + 1, 1024, candidatos);
            std::vector<std::size_t>& vecinos = grafo_[g];
            for (std::size_t c = 0; c != candidatos.size() && vecinos.size() < gradoGrafo; ++c) {
                std::size_t candidato = candidatos[c].second;
                if (candidato == g)
                    continue;
                bool conserva = true;
                for (std::size_t s : vecinos) {
                    float entreEllos = distanciaCuadrada(centroides_.data() + candidato * dimensiones_,
                                                         centroides_.data() + s * dimensiones_, dimensiones_);
                    if (entreEllos < candidatos[c].first) {
                        conserva = false;
                        break;
                    }
                }
                if (conserva)
                    vecinos.push_back(candidato);
            }
        }

        std::vector<std::vector<std::size_t>> inversos(cantidad);
        for (std::size_t g = 0; g != cantidad; ++g)
            for (std::size_t c : grafo_[g])
                inversos[c].push_back(g);
        for (std::size_t g = 0; g != cantidad; ++g)
            for (std::size_t r : inversos[g]) {
                if (grafo_[g].size() >= gradoGrafo)
                    break;
                if (std::find(grafo_[g].begin(), grafo_[g].end(), r) == grafo_[g].end())
                    grafo_[g].push_back(r);
            }

        std::size_t menor = grafo_[0].size();
        std::size_t mayor = grafo_[0].size();
        std::size_t suma = 0;
        for (std::size_t g = 0; g != cantidad; ++g) {
            menor = (std::min)(menor, grafo_[g].size());
            mayor = (std::max)(mayor, grafo_[g].size());
            suma += grafo_[g].size();
        }
        std::printf("Grafo RNG: grado minimo %zu, maximo %zu, promedio %.1f\n", menor, mayor, (double)suma / cantidad);
    }

    void buscarEnGrafo(float const* consulta, std::size_t cuantos, std::size_t maxRevisar,
                       std::vector<std::pair<float, std::size_t>>& salida) const {
        std::vector<std::pair<float, std::size_t>> semillas;
        buscarEnBkt(consulta, 16, 64, semillas);

        std::vector<char> visitados(grupos_.size(), 0);
        std::priority_queue<std::pair<float, std::size_t>, std::vector<std::pair<float, std::size_t>>,
                            std::greater<std::pair<float, std::size_t>>>
            frontera;
        std::priority_queue<std::pair<float, std::size_t>> mejores;

        for (std::size_t i = 0; i != semillas.size(); ++i) {
            visitados[semillas[i].second] = 1;
            frontera.push(semillas[i]);
            mejores.push(semillas[i]);
            if (mejores.size() > cuantos)
                mejores.pop();
        }

        std::size_t revisados = semillas.size();
        while (!frontera.empty() && revisados < maxRevisar) {
            std::pair<float, std::size_t> actual = frontera.top();
            frontera.pop();
            if (mejores.size() >= cuantos && actual.first > mejores.top().first)
                break;
            for (std::size_t vecino : grafo_[actual.second]) {
                if (visitados[vecino])
                    continue;
                visitados[vecino] = 1;
                float distancia = distanciaCuadrada(consulta, centroides_.data() + vecino * dimensiones_, dimensiones_);
                ++revisados;
                if (mejores.size() < cuantos || distancia < mejores.top().first) {
                    frontera.push({distancia, vecino});
                    mejores.push({distancia, vecino});
                    if (mejores.size() > cuantos)
                        mejores.pop();
                }
            }
        }

        salida.resize(mejores.size());
        for (std::size_t i = salida.size(); i != 0; --i) {
            salida[i - 1] = mejores.top();
            mejores.pop();
        }
    }

    template <typename metric_at>
    void probarGrafo(metric_at&& metrica) const {
        std::size_t consultas = 200;
        std::size_t cuantos = 64;
        std::size_t total = cantidad_.load();
        std::size_t valores[] = {256, 512, 1024, 2048};

        for (std::size_t maxRevisar : valores) {
            std::size_t aciertos = 0;
            double segundosGrafo = 0;
            double segundosLineal = 0;

            for (std::size_t q = 0; q != consultas; ++q) {
                float const* consulta = vectorEn(metrica, q * (total / consultas));
                auto inicioLineal = std::chrono::steady_clock::now();
                std::vector<std::pair<float, std::size_t>> exactos(grupos_.size());

                for (std::size_t g = 0; g != grupos_.size(); ++g)
                    exactos[g] = {distanciaCuadrada(consulta, centroides_.data() + g * dimensiones_, dimensiones_), g};

                std::partial_sort(exactos.begin(), exactos.begin() + cuantos, exactos.end());
                segundosLineal += std::chrono::duration<double>(std::chrono::steady_clock::now() - inicioLineal).count();

                auto inicioGrafo = std::chrono::steady_clock::now();
                std::vector<std::pair<float, std::size_t>> hallados;
                buscarEnGrafo(consulta, cuantos, maxRevisar, hallados);
                segundosGrafo += std::chrono::duration<double>(std::chrono::steady_clock::now() - inicioGrafo).count();

                for (std::size_t i = 0; i != cuantos; ++i)
                    for (std::size_t j = 0; j != hallados.size(); ++j)
                        if (exactos[i].second == hallados[j].second) {
                            ++aciertos;
                            break;
                        }
            }
            std::printf("Grafo revisando %zu centroides: acierta %.3f de los %zu mas cercanos, %.0f us por consulta (lineal %.0f us)\n", maxRevisar, (double)aciertos / (consultas * cuantos), cuantos, segundosGrafo / consultas * 1e6, segundosLineal / consultas * 1e6);
        }
    }

    std::vector<std::vector<std::size_t>> grafo_;
    
    template <typename metric_at>
    void construirListas(metric_at&& metrica) {
        std::size_t total = 0;
        for (std::size_t g = 0; g != grupos_.size(); ++g)
            total += grupos_[g].size() + replicas_[g].size(); 

        listasInicio_.assign(grupos_.size() + 1, 0);
        listasSlots_.clear();
        listasSlots_.reserve(total);
        listasDatos_.clear();
        listasDatos_.reserve(total * dimensiones_);

        for (std::size_t g = 0; g != grupos_.size(); ++g) {
            listasInicio_[g] = listasSlots_.size();
            for (std::size_t i = 0; i != grupos_[g].size(); ++i) {
                std::size_t slot = grupos_[g][i];
                float const* vector = vectorEn(metrica, slot);
                listasSlots_.push_back(slot);
                listasDatos_.insert(listasDatos_.end(), vector, vector + dimensiones_);
            }

            for (std::size_t i = 0; i != replicas_[g].size(); ++i) {
                std::size_t slot = replicas_[g][i];
                float const* vector = vectorEn(metrica, slot);
                listasSlots_.push_back(slot);
                listasDatos_.insert(listasDatos_.end(), vector, vector + dimensiones_);
            }
        }
        listasInicio_[grupos_.size()] = listasSlots_.size();

        std::size_t distintos = 0;
        for (std::size_t i = 0; i != listasSlots_.size(); ++i)
            if (std::memcmp(vectorEn(metrica, listasSlots_[i]), listasDatos_.data() + i * dimensiones_,
                            dimensiones_ * sizeof(float)) != 0)
                ++distintos;

        std::printf("Listas contiguas: %zu vectores (esperado %zu), %.1f MB, copias distintas del original: %zu\n",
                    listasSlots_.size(), total, listasDatos_.size() * sizeof(float) / 1048576.0, distintos);
    }

    static constexpr float epsilonReplica = 0.1f;

    template <typename metric_at>
    void construirReplicas(metric_at&& metrica) {
        std::size_t total = cantidad_.load();
        std::vector<std::size_t> principal(total, 0);
        for (std::size_t g = 0; g != grupos_.size(); ++g)
            for (std::size_t i = 0; i != grupos_[g].size(); ++i)
                principal[grupos_[g][i]] = g;

        std::size_t hilos = (std::max)(std::size_t(1), std::size_t(std::thread::hardware_concurrency()));
        std::vector<std::vector<std::pair<std::size_t, std::size_t>>> porHilo(hilos);
        std::vector<std::thread> trabajadores;
        for (std::size_t h = 0; h != hilos; ++h)
            trabajadores.emplace_back([&, h]() {
                for (std::size_t slot = h; slot < total; slot += hilos)
                    replicasDe(metrica, slot, principal[slot], epsilonReplica, porHilo[h]);
            });
        for (std::size_t h = 0; h != hilos; ++h)
            trabajadores[h].join();

        replicas_.assign(grupos_.size(), {});
        std::size_t copias = 0;
        for (std::size_t h = 0; h != hilos; ++h)
            for (std::size_t i = 0; i != porHilo[h].size(); ++i) {
                replicas_[porHilo[h][i].first].push_back(porHilo[h][i].second);
                ++copias;
            }
        std::printf("Replicas creadas: %zu, promedio %.2f copias por vector\n", copias, 1.0 + (double)copias / total);
    }

    std::vector<std::vector<std::size_t>> replicas_;
    
    std::vector<std::size_t> listasInicio_;
    std::vector<std::size_t> listasSlots_;
    std::vector<float> listasDatos_;
    
    static constexpr std::size_t candidatosReplica = 32;

    template <typename metric_at>
    void replicasDe(metric_at&& metrica, std::size_t slot, std::size_t principal, float epsilon, std::vector<std::pair<std::size_t, std::size_t>>& salida) const {
        std::vector<std::pair<float, std::size_t>> cercanos;
        buscarEnGrafo(vectorEn(metrica, slot), candidatosReplica, 256, cercanos);
        if (cercanos.empty())
            return;

        float limite = (1.0f + epsilon) * cercanos[0].first;
        std::size_t anterior = principal;
        std::size_t elegidos = 1;
        for (std::size_t c = 0; c != cercanos.size() && elegidos < maxReplicas; ++c) {
            std::size_t centroide = cercanos[c].second;
            if (centroide == principal)
                continue;
            if (cercanos[c].first > limite)
                break;
            float entreCentroides = distanciaCuadrada(centroides_.data() + centroide * dimensiones_,
                                                      centroides_.data() + anterior * dimensiones_, dimensiones_);
            if (cercanos[c].first > entreCentroides)
                continue;
            salida.push_back({centroide, slot});
            anterior = centroide;
            ++elegidos;
        }
    }

    template <typename metric_at>
    void probarReplicas(metric_at&& metrica) const {
        std::size_t total = cantidad_.load();
        std::size_t muestra = 5000;
        std::vector<std::size_t> principal(total, 0);
        for (std::size_t g = 0; g != grupos_.size(); ++g)
            for (std::size_t i = 0; i != grupos_[g].size(); ++i)
                principal[grupos_[g][i]] = g;

        float valores[] = {0.1f, 0.5f, 1.0f, 3.0f, 10.0f};
        for (float epsilon : valores) {
            std::size_t copias = 0;
            std::vector<std::pair<std::size_t, std::size_t>> salida;
            for (std::size_t q = 0; q != muestra; ++q) {
                std::size_t slot = q * (total / muestra);
                salida.clear();
                replicasDe(metrica, slot, principal[slot], epsilon, salida);
                copias += 1 + salida.size();
            }
            std::printf("Replicacion con epsilon %.1f: %.2f copias por vector en promedio\n", epsilon,
                        (double)copias / muestra);
        }
    }
    
    static float distanciaCuatro(float const* a, float const* b, std::size_t dimensiones) noexcept {
        float s0 = 0, s1 = 0, s2 = 0, s3 = 0;
        std::size_t d = 0;
        for (; d + 4 <= dimensiones; d += 4) {
            float d0 = a[d] - b[d];
            float d1 = a[d + 1] - b[d + 1];
            float d2 = a[d + 2] - b[d + 2];
            float d3 = a[d + 3] - b[d + 3];
            s0 += d0 * d0;
            s1 += d1 * d1;
            s2 += d2 * d2;
            s3 += d3 * d3;
        }
        for (; d != dimensiones; ++d) {
            float x = a[d] - b[d];
            s0 += x * x;
        }
        return (s0 + s1) + (s2 + s3);
    }

    static float distanciaAvx(float const* a, float const* b, std::size_t dimensiones) noexcept {
        __m256 acumulado0 = _mm256_setzero_ps();
        __m256 acumulado1 = _mm256_setzero_ps();
        __m256 acumulado2 = _mm256_setzero_ps();
        __m256 acumulado3 = _mm256_setzero_ps();
        std::size_t d = 0;

        for (; d + 32 <= dimensiones; d += 32) {
            __m256 d0 = _mm256_sub_ps(_mm256_loadu_ps(a + d), _mm256_loadu_ps(b + d));
            __m256 d1 = _mm256_sub_ps(_mm256_loadu_ps(a + d + 8), _mm256_loadu_ps(b + d + 8));
            __m256 d2 = _mm256_sub_ps(_mm256_loadu_ps(a + d + 16), _mm256_loadu_ps(b + d + 16));
            __m256 d3 = _mm256_sub_ps(_mm256_loadu_ps(a + d + 24), _mm256_loadu_ps(b + d + 24));
            acumulado0 = _mm256_add_ps(acumulado0, _mm256_mul_ps(d0, d0));
            acumulado1 = _mm256_add_ps(acumulado1, _mm256_mul_ps(d1, d1));
            acumulado2 = _mm256_add_ps(acumulado2, _mm256_mul_ps(d2, d2));
            acumulado3 = _mm256_add_ps(acumulado3, _mm256_mul_ps(d3, d3));
        }

        for (; d + 8 <= dimensiones; d += 8) {
            __m256 diferencia = _mm256_sub_ps(_mm256_loadu_ps(a + d), _mm256_loadu_ps(b + d));
            acumulado0 = _mm256_add_ps(acumulado0, _mm256_mul_ps(diferencia, diferencia));
        }

        acumulado0 = _mm256_add_ps(_mm256_add_ps(acumulado0, acumulado1), _mm256_add_ps(acumulado2, acumulado3));
        float parcial[8];
        _mm256_storeu_ps(parcial, acumulado0);

        float suma = ((parcial[0] + parcial[1]) + (parcial[2] + parcial[3])) + ((parcial[4] + parcial[5]) + (parcial[6] + parcial[7]));
        
        for (; d != dimensiones; ++d) {
            float x = a[d] - b[d];
            suma += x * x;
        }

        return suma;
    }

    template <typename metric_at>
    void medirDistancias(metric_at&& metrica) const {
        std::size_t repeticiones = 500000;
        std::size_t total = listasSlots_.size();
        float const* consulta = vectorEn(metrica, 0);
        byte_t const* bytesConsulta = reinterpret_cast<byte_t const*>(consulta);
        double control = 0;

        auto inicio = std::chrono::steady_clock::now();
        for (std::size_t i = 0; i != repeticiones; ++i)
            control += metrica(bytesConsulta, reinterpret_cast<byte_t const*>(listasDatos_.data() + (i % total) * dimensiones_));
        double nsMetrica = std::chrono::duration<double>(std::chrono::steady_clock::now() - inicio).count() / repeticiones * 1e9;

        inicio = std::chrono::steady_clock::now();
        for (std::size_t i = 0; i != repeticiones; ++i)
            control += distanciaCuadrada(consulta, listasDatos_.data() + (i % total) * dimensiones_, dimensiones_);
        double nsSimple = std::chrono::duration<double>(std::chrono::steady_clock::now() - inicio).count() / repeticiones * 1e9;

        inicio = std::chrono::steady_clock::now();
        for (std::size_t i = 0; i != repeticiones; ++i)
            control += distanciaCuatro(consulta, listasDatos_.data() + (i % total) * dimensiones_, dimensiones_);
        double nsCuatro = std::chrono::duration<double>(std::chrono::steady_clock::now() - inicio).count() / repeticiones * 1e9;

        inicio = std::chrono::steady_clock::now();
        for (std::size_t i = 0; i != repeticiones; ++i)
            control += distanciaAvx(consulta, listasDatos_.data() + (i % total) * dimensiones_, dimensiones_);
        double nsAvx = std::chrono::duration<double>(std::chrono::steady_clock::now() - inicio).count() / repeticiones * 1e9;

        std::printf("Costo por distancia: USearch %.0f ns, bucle simple %.0f ns, 4 acumuladores %.0f ns, AVX2 %.0f ns (control %.3g)\n",
                    nsMetrica, nsSimple, nsCuatro, nsAvx, control);
    }
    
    void guardarListas(char const* ruta) const {
        std::FILE* archivo = std::fopen(ruta, "wb");
        if (!archivo)
            return;

        for (std::size_t i = 0; i != listasSlots_.size(); ++i) {
            std::uint32_t slot = static_cast<std::uint32_t>(listasSlots_[i]);
            std::fwrite(&slot, sizeof(slot), 1, archivo);
            std::fwrite(listasDatos_.data() + i * dimensiones_, sizeof(float), dimensiones_, archivo);
        }
        std::fclose(archivo);
    }

    std::size_t verificarListas(char const* ruta) const {
        std::FILE* archivo = std::fopen(ruta, "rb");
        if (!archivo)
            return listasSlots_.size();

        std::vector<float> lectura(dimensiones_);
        std::size_t distintos = 0;

        for (std::size_t i = 0; i != listasSlots_.size(); ++i) {
            std::uint32_t slot = 0;
            if (std::fread(&slot, sizeof(slot), 1, archivo) != 1 || std::fread(lectura.data(), sizeof(float), dimensiones_, archivo) != dimensiones_) {
                ++distintos;
                break;
            }
            if (slot != listasSlots_[i] || std::memcmp(lectura.data(), listasDatos_.data() + i * dimensiones_, dimensiones_ * sizeof(float)) != 0)
                ++distintos;
        }
        std::fclose(archivo);
        return distintos;
    }
    
    bool abrirListas(char const* ruta) {
        tamanoEntrada_ = sizeof(std::uint32_t) + dimensiones_ * sizeof(float);
        HANDLE archivo = CreateFileA(ruta, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (archivo == INVALID_HANDLE_VALUE)
            return false;
        HANDLE mapa = CreateFileMappingA(archivo, nullptr, PAGE_READONLY, 0, 0, nullptr);
        if (mapa == nullptr) {
            CloseHandle(archivo);
            return false;
        }
        void* direccion = MapViewOfFile(mapa, FILE_MAP_READ, 0, 0, 0);
        if (direccion == nullptr) {
            CloseHandle(mapa);
            CloseHandle(archivo);
            return false;
        }
        archivoListas_ = archivo;
        mapaListas_ = mapa;
        listasMapa_ = static_cast<unsigned char const*>(direccion);
        return true;
    }

    void* archivoListas_{nullptr};
    void* mapaListas_{nullptr};
    unsigned char const* listasMapa_{nullptr};
    std::size_t tamanoEntrada_{0};

    std::vector<NodoBkt> nodosBkt_;
    std::size_t raizInicio_{0};
    std::size_t raizFin_{0};
    
    index_config_t configuracion_;
    index_limits_t limites_ = index_limits_t(0, 0);
    std::size_t capacidad_{0};
    std::atomic<std::size_t> cantidad_{0};
    std::vector<vector_key_t> claves_;
    std::size_t dimensiones_{0};
    std::vector<float> centroides_;
    std::vector<std::vector<std::size_t>> grupos_;
    double epsilonPoda_{1e30};
};

} // namespace usearch
} // namespace unum