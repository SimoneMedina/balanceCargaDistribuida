#include <iostream>
#include <vector>
#include <thread>
#include <queue>
#include <deque>
#include <mutex>
#include <chrono>
#include <random>
#include <fstream>

using namespace std;
using namespace chrono;

// =====================================================
// CONFIGURACIÓN
// =====================================================

const int NUM_SERVIDORES = 3;
const int REPETICIONES = 10;

// =====================================================
// GENERAR PETICIONES (CARGA VARIABLE)
// =====================================================

vector<int> generarPeticiones(int numPeticiones) {
    vector<int> peticiones;
    random_device rd;
    mt19937 gen(rd());
    uniform_int_distribution<> dist(50, 200); // ms

    for (int i = 0; i < numPeticiones; i++) {
        peticiones.push_back(dist(gen));
    }
    return peticiones;
}

// =====================================================
// BALANCEO CENTRALIZADO
// =====================================================

double balanceoCentralizado(const vector<int>& peticiones) {
    queue<int> cola;
    mutex mtx;

    for (int p : peticiones)
        cola.push(p);

    auto inicio = high_resolution_clock::now();

    auto servidor = [&]() {
        while (true) {
            int tarea;
            {
                lock_guard<mutex> lock(mtx);
                if (cola.empty()) return;
                tarea = cola.front();
                cola.pop();
            }
            this_thread::sleep_for(milliseconds(tarea));
        }
        };

    vector<thread> hilos;
    for (int i = 0; i < NUM_SERVIDORES; i++)
        hilos.emplace_back(servidor);

    for (auto& h : hilos)
        h.join();

    auto fin = high_resolution_clock::now();
    return duration<double>(fin - inicio).count();
}

// =====================================================
// BALANCEO REACTIVO
// =====================================================

double balanceoReactivo(const vector<int>& peticiones) {
    vector<queue<int>> colas(NUM_SERVIDORES);
    vector<mutex> mutexes(NUM_SERVIDORES);

    for (size_t i = 0; i < peticiones.size(); i++)
        colas[i % NUM_SERVIDORES].push(peticiones[i]);

    auto inicio = high_resolution_clock::now();

    auto servidor = [&](int id) {
        while (true) {
            int tarea = -1;

            {
                lock_guard<mutex> lock(mutexes[id]);
                if (!colas[id].empty()) {
                    tarea = colas[id].front();
                    colas[id].pop();
                }
            }

            if (tarea == -1) {
                int maxCola = -1, maxSize = 0;

                for (int i = 0; i < NUM_SERVIDORES; i++) {
                    lock_guard<mutex> lock(mutexes[i]);
                    if (colas[i].size() > maxSize) {
                        maxSize = colas[i].size();
                        maxCola = i;
                    }
                }

                if (maxSize == 0) return;

                {
                    lock_guard<mutex> lock(mutexes[maxCola]);
                    if (!colas[maxCola].empty()) {
                        tarea = colas[maxCola].front();
                        colas[maxCola].pop();
                    }
                }
            }

            if (tarea != -1)
                this_thread::sleep_for(milliseconds(tarea));
        }
        };

    vector<thread> hilos;
    for (int i = 0; i < NUM_SERVIDORES; i++)
        hilos.emplace_back(servidor, i);

    for (auto& h : hilos)
        h.join();

    auto fin = high_resolution_clock::now();
    return duration<double>(fin - inicio).count();
}

// =====================================================
// BALANCEO DISTRIBUIDO – WORK STEALING
// =====================================================

double balanceoDistribuido(const vector<int>& peticiones) {
    vector<deque<int>> colas(NUM_SERVIDORES);
    mutex mtx;

    for (size_t i = 0; i < peticiones.size(); i++)
        colas[i % NUM_SERVIDORES].push_back(peticiones[i]);

    auto inicio = high_resolution_clock::now();

    auto servidor = [&](int id) {
        while (true) {
            int tarea = -1;

            {
                lock_guard<mutex> lock(mtx);
                if (!colas[id].empty()) {
                    tarea = colas[id].front();
                    colas[id].pop_front();
                }
                else {
                    for (int i = 0; i < NUM_SERVIDORES; i++) {
                        if (i != id && !colas[i].empty()) {
                            tarea = colas[i].back();
                            colas[i].pop_back();
                            break;
                        }
                    }
                }
            }

            if (tarea == -1) return;

            this_thread::sleep_for(milliseconds(tarea));
        }
        };

    vector<thread> hilos;
    for (int i = 0; i < NUM_SERVIDORES; i++)
        hilos.emplace_back(servidor, i);

    for (auto& h : hilos)
        h.join();

    auto fin = high_resolution_clock::now();
    return duration<double>(fin - inicio).count();
}

// =====================================================
// MAIN – EXPERIMENTO COMPLETO
// =====================================================

int main() {
    vector<int> cargas = { 30, 60, 120 };

    ofstream archivo("resultados_balanceo.csv");
    archivo << "carga,tecnica,ejecucion,tiempo\n";

    for (int carga : cargas) {
        for (int ejec = 1; ejec <= REPETICIONES; ejec++) {

            auto peticiones = generarPeticiones(carga);

            double t1 = balanceoCentralizado(peticiones);
            archivo << carga << ",Centralizado," << ejec << "," << t1 << "\n";

            double t2 = balanceoReactivo(peticiones);
            archivo << carga << ",Reactivo," << ejec << "," << t2 << "\n";

            double t3 = balanceoDistribuido(peticiones);
            archivo << carga << ",Distribuido," << ejec << "," << t3 << "\n";

            cout << "Carga " << carga
                << " | Ejecucion " << ejec << " completada\n";
        }
    }

    archivo.close();
    cout << "\nResultados guardados en resultados_balanceo.csv\n";
    return 0;
}