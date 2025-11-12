#include <iostream>
#include <vector>
#include <map>
#include <set>
#include <queue>
#include <algorithm>
#include <random>
#include <iomanip>
#include <locale>
#include <string>
#include <cmath>
#define NOMINMAX
#include <windows.h>

using namespace std;

enum class TaskState {
    NotStarted,
    Ready,
    Running,
    Finished
};

class Agent {
public:
    int id;
    set<int> tasks;
    queue<int> queue;
    bool busy;
    double workTime;

    Agent() : id(0), busy(false), workTime(0.0) {}
    Agent(int id) : id(id), busy(false), workTime(0.0) {}
};

class Task {
public:
    int id;
    double time;
    vector<int> next;
    vector<int> prev;
    TaskState state;

    Task() : id(0), time(0.0), state(TaskState::NotStarted) {}
    Task(int id, double time) : id(id), time(time), state(TaskState::NotStarted) {}
};

class Event {
public:
    double time;
    int taskId;
    int AgentId;

    Event(double time, int taskId, int AgentId)
        : time(time), taskId(taskId), AgentId(AgentId) {
    }

    bool operator>(const Event& other) const {
        if (abs(time - other.time) > 1e-9) return time > other.time;
        if (taskId != other.taskId) return taskId > other.taskId;
        return AgentId > other.AgentId;
    }
};

class Sim {
public:
    double failProb = 0.05;
    mt19937 rnd;

    map<int, Task> tasks;
    map<int, Agent> agents;
    set<pair<int, int>> macEdg;
    map<int, int> assignment;
    priority_queue<Event, vector<Event>, greater<Event>> events;

    double curTime = 0.0;
    double totalTime = 0.0;

    Sim(int seed = 123) : rnd(seed) {}

    void addTask(int id, double time) {
        tasks.emplace(id, Task(id, time));
        assignment[id] = -1;
    }

    void addEdge(int from, int to) {
        tasks[from].next.push_back(to);
        tasks[to].prev.push_back(from);
    }

    void addAgent(int id) {
        agents.emplace(id, Agent(id));
    }

    void connect(int a, int b) {
        int x = min(a, b);
        int y = max(a, b);
        macEdg.insert({ x, y });
    }

    bool isConnected(int a, int b) const {
        if (a == b) return true;
        int x = min(a, b);
        int y = max(a, b);
        return macEdg.find({ x, y }) != macEdg.end();
    }

    vector<int> getStart() const {
        vector<int> result;
        for (const auto& kv : tasks) {
            if (kv.second.prev.empty()) {
                result.push_back(kv.first);
            }
        }
        return result;
    }

    vector<int> getReady() const {
        vector<int> result;
        for (const auto& kv : tasks) {
            if (kv.second.state == TaskState::NotStarted) {
                bool allDone = true;
                for (int p : kv.second.prev) {
                    if (tasks.at(p).state != TaskState::Finished) {
                        allDone = false;
                        break;
                    }
                }
                if (allDone) {
                    result.push_back(kv.first);
                }
            }
        }
        return result;
    }

    void distribute() {
        vector<Task*> taskList;
        for (auto& kv : tasks) {
            taskList.push_back(&kv.second);
        }
        sort(taskList.begin(), taskList.end(),
            [](const Task* a, const Task* b) { return a->time > b->time; });

        map<int, double> load;
        for (const auto& kv : agents) {
            load[kv.first] = 0.0;
        }

        for (Task* t : taskList) {
            int best = min_element(load.begin(), load.end(),
                [](const pair<int, double>& a, const pair<int, double>& b) {
                    return a.second < b.second;
                })->first;
            assignment[t->id] = best;
            agents[best].tasks.insert(t->id);
            load[best] += t->time;
        }
    }

    void rebalance() {
        vector<Task*> pending;
        for (auto& kv : tasks) {
            if (kv.second.state == TaskState::NotStarted ||
                kv.second.state == TaskState::Ready) {
                pending.push_back(&kv.second);
            }
        }

        if (pending.empty()) return;

        map<int, double> load;
        for (const auto& kv : agents) {
            double sum = 0.0;
            for (int tid : kv.second.tasks) {
                if (tasks[tid].state != TaskState::Finished) {
                    sum += tasks[tid].time;
                }
            }
            load[kv.first] = sum;
        }

        for (auto& kv : agents) {
            kv.second.tasks.clear();
        }

        sort(pending.begin(), pending.end(),
            [](const Task* a, const Task* b) { return a->time > b->time; });

        for (Task* t : pending) {
            int best = min_element(load.begin(), load.end(),
                [](const pair<int, double>& a, const pair<int, double>& b) {
                    return a.second < b.second;
                })->first;
            agents[best].tasks.insert(t->id);
            load[best] += t->time;
            assignment[t->id] = best;
        }

        for (Task* t : pending) {
            if (t->state == TaskState::NotStarted) {
                bool allDone = true;
                for (int p : t->prev) {
                    if (tasks[p].state != TaskState::Finished) {
                        allDone = false;
                        break;
                    }
                }
                if (allDone) {
                    t->state = TaskState::Ready;
                }
            }
        }
    }

    double run(bool verbose = true) {
        curTime = 0.0;
        while (!events.empty()) events.pop();

        for (auto& kv : tasks) {
            kv.second.state = TaskState::NotStarted;
        }
        for (auto& kv : agents) {
            kv.second.busy = false;
            kv.second.tasks.clear();
            while (!kv.second.queue.empty()) kv.second.queue.pop();
            kv.second.workTime = 0.0;
        }

        distribute();
        if (verbose) {
            cout << "\nНачальное распределение модулей по агентам:\n";
            for (const auto& kv : assignment) {
                if (kv.second != -1) {
                    cout << "  Модуль " << kv.first << " -> Агент " << kv.second
                        << " (нагрузка: " << fixed << setprecision(2)
                        << tasks[kv.first].time << ")\n";
                }
            }
            cout << "\n";
        }

        vector<int> start = getStart();
        for (int id : start) {
            tasks[id].state = TaskState::Ready;
        }

        schedule(verbose);

        while (!events.empty()) {
            Event ev = events.top();
            events.pop();
            curTime = ev.time;

            int tid = ev.taskId;
            int wid = ev.AgentId;

            if (tasks[tid].state == TaskState::Finished) continue;

            tasks[tid].state = TaskState::Finished;
            agents[wid].busy = false;
            agents[wid].workTime += tasks[tid].time;

            if (verbose) {
                cout << "t=" << fixed << setprecision(3) << curTime
                    << ": Модуль " << tid << " завершен на агенте " << wid << "\n";
            }

            for (int s : tasks[tid].next) {
                if (tasks[s].state == TaskState::NotStarted) {
                    bool allDone = true;
                    for (int p : tasks[s].prev) {
                        if (tasks[p].state != TaskState::Finished) {
                            allDone = false;
                            break;
                        }
                    }
                    if (allDone) {
                        tasks[s].state = TaskState::Ready;
                    }
                }
            }

            while (!events.empty()) {
                Event next = events.top();
                if (abs(next.time - curTime) < 1e-9) {
                    events.pop();
                    int tid2 = next.taskId;
                    int wid2 = next.AgentId;

                    if (tasks[tid2].state != TaskState::Finished) {
                        tasks[tid2].state = TaskState::Finished;
                        agents[wid2].busy = false;
                        agents[wid2].workTime += tasks[tid2].time;

                        if (verbose) {
                            cout << "t=" << fixed << setprecision(3) << curTime
                                << ": Модуль " << tid2 << " завершен на агенте " << wid2 << "\n";
                        }

                        for (int s : tasks[tid2].next) {
                            if (tasks[s].state == TaskState::NotStarted) {
                                bool allDone = true;
                                for (int p : tasks[s].prev) {
                                    if (tasks[p].state != TaskState::Finished) {
                                        allDone = false;
                                        break;
                                    }
                                }
                                if (allDone) {
                                    tasks[s].state = TaskState::Ready;
                                }
                            }
                        }
                    }
                }
                else {
                    break;
                }
            }

            rebalance();
            if (verbose) {
                cout << "\nПерераспределение после t=" << fixed << setprecision(3) << curTime << ":\n";
                for (const auto& kv : assignment) {
                    if (kv.second != -1 &&
                        (tasks[kv.first].state == TaskState::NotStarted ||
                            tasks[kv.first].state == TaskState::Ready)) {
                        cout << "  Модуль " << kv.first << " -> Агент " << kv.second << "\n";
                    }
                }
                cout << "\n";
            }

            schedule(verbose);
        }

        totalTime = curTime;
        if (verbose) {
            cout << "\nРезультаты симуляции:\n";
            cout << "  Общее время выполнения: " << fixed << setprecision(3)
                << totalTime << " сек\n";
            cout << "\n  Статистика по агентам:\n";
            for (const auto& kv : agents) {
                double util = totalTime > 0 ? (kv.second.workTime / totalTime * 100.0) : 0.0;
                cout << "    Агент " << kv.first << ": занятость " << fixed << setprecision(1)
                    << util << "% (" << setprecision(3) << kv.second.workTime
                    << " / " << totalTime << " сек)\n";
            }
        }

        return totalTime;
    }

private:
    void schedule(bool verbose) {
        vector<Task*> ready;
        for (auto& kv : tasks) {
            if (kv.second.state == TaskState::Ready) {
                ready.push_back(&kv.second);
            }
        }

        sort(ready.begin(), ready.end(),
            [](const Task* a, const Task* b) { return a->time > b->time; });

        for (Task* t : ready) {
            int wid = assignment[t->id];
            if (wid == -1) continue;

            Agent& w = agents[wid];
            if (!w.busy) {
                start(t->id, w.id, curTime, verbose);
            }
        }
    }

    void start(int tid, int wid, double startTime, bool verbose) {
        tasks[tid].state = TaskState::Running;
        agents[wid].busy = true;
        double execTime = tasks[tid].time;

        uniform_real_distribution<double> dist(0.0, 1.0);
        double r = dist(rnd);

        if (r < failProb) {
            double failAfter = dist(rnd) * execTime;
            double failTime = startTime + failAfter;

            agents[wid].busy = false;
            tasks[tid].state = TaskState::NotStarted;

            if (verbose) {
                cout << "t=" << fixed << setprecision(3) << failTime
                    << ": СБОЙ на агенте " << wid << "; модуль " << tid << "\n";
            }

            rebalance();
            schedule(verbose);
        }
        else {
            double finishTime = startTime + execTime;
            Event ev(finishTime, tid, wid);
            events.push(ev);

            if (verbose) {
                cout << "t=" << fixed << setprecision(3) << startTime
                    << ": Запуск модуля " << tid << " на агенте " << wid
                    << ", завершение в " << finishTime << "\n";
            }
        }
    }
};

struct TestData {
    int seed;
    vector<pair<int, double>> tasks;
    vector<pair<int, int>> edges;
    vector<int> agents;
    vector<pair<int, int>> connections;
};

void runTest(int num, const TestData& data) {
    cout << "\nТест " << num << "\n";

    Sim sim(data.seed);
    sim.failProb = 0.05;

    for (auto& t : data.tasks) {
        sim.addTask(t.first, t.second);
    }
    for (auto& e : data.edges) {
        sim.addEdge(e.first, e.second);
    }
    for (int a : data.agents) {
        sim.addAgent(a);
    }
    for (auto& c : data.connections) {
        sim.connect(c.first, c.second);
    }

    double totalTime = sim.run(true);
    cout << "\nТест " << num << " завершен. Время выполнения: " << fixed << setprecision(3)
        << totalTime << " сек\n";
    cout << "\n===========================================================\n";
}

int main() {
    setlocale(LC_ALL, "rus");

    TestData tests[] = {
        {88, {{1,1.5}, {2,2.5}, {3,1.8}, {4,3.0}, {5,2.2}},
         {{1,2}, {2,3}, {3,4}, {4,5}}, {1,2}, {{1,2}}},

        {256, {{1,1.5}, {2,1.5}, {3,1.5}, {4,1.5}, {5,1.5}, {6,1.5}},
         {{1,2}, {1,3}, {2,4}, {3,5}, {4,6}, {5,6}}, {1,2,3}, {{1,2}, {2,3}}},

        {512, {{1,1.1}, {2,1.9}, {3,2.3}, {4,1.7}, {5,2.6}, {6,1.3}, {7,2.4}, {8,1.8}},
         {{1,2}, {1,3}, {2,4}, {3,5}, {4,6}, {5,6}, {6,7}, {7,8}},
         {1,2,3,4}, {{1,2}, {1,3}, {1,4}, {2,3}, {2,4}, {3,4}}}
    };

    for (int i = 0; i < 3; i++) {
        runTest(i + 1, tests[i]);
    }

    cout << "\nВсе тесты завершены\n";

    return 0;
}
