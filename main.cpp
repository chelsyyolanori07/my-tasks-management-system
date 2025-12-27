#include <iostream>
#include <string>
#include <vector>
#include <fstream>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <map>
#include <limits>

#ifdef _WIN32
#include <windows.h>
#include <process.h>
#else
#include <pthread.h>
#include <unistd.h>
#endif

using namespace std;

// ==================== STRUKTUR DATA ====================

struct Task {
    int id;
    string name;
    string course;
    string category;
    string type;
    time_t deadline;
    bool completed;
    time_t createdAt;
    time_t completedAt;
    time_t lastNotified;
    bool notified3Hours;
    bool notified1Hour;
    bool notified30Min;
    bool notified5Min;
    bool notifiedOverdue;
};

struct DLLNode {
    Task data;
    DLLNode* prev;
    DLLNode* next;
};

struct BSTNode {
    string key;
    vector<int> taskIds;
    BSTNode* left;
    BSTNode* right;
};

struct QueueNode {
    int taskId;
    QueueNode* next;
};

struct StackNode {
    string operation;
    Task taskSnapshot;
    StackNode* next;
};

// ==================== GLOBAL VARIABLES ====================

// Double Linked List - Database utama
DLLNode* g_head = NULL;
DLLNode* g_tail = NULL;
int g_taskCounter = 0;

// Binary Search Tree - Hierarki akademik
BSTNode* g_bstRoot = NULL;

// Queue - Prioritas deadline
QueueNode* g_queueFront = NULL;
QueueNode* g_queueRear = NULL;

// Stack - Undo system
StackNode* g_undoStack = NULL;
int g_undoStackSize = 0;
const int MAX_UNDO = 10;

// Stack - Redo system (NEW)
StackNode* g_redoStack = NULL;
int g_redoStackSize = 0;
const int MAX_REDO = 10;

// Index system untuk pencarian cepat
map<int, DLLNode*> g_taskIndex;

// Statistik
int g_totalCompleted = 0;
int g_totalOverdue = 0;

// Threading
bool g_monitoringActive = true;
#ifdef _WIN32
HANDLE g_monitorThread;
#else
pthread_t g_monitorThread;
#endif

// ==================== HELPER FUNCTIONS ====================

// Fungsi untuk membersihkan terminal
void clearTerminal() {
#ifdef _WIN32
    system("cls");
#else
    system("clear");
#endif
}

template <typename T>
string toString(T value) {
    ostringstream os;
    os << value;
    return os.str();
}

string trim(const string& str) {
    size_t first = str.find_first_not_of(" \t\n\r");
    if (first == string::npos) return "";
    size_t last = str.find_last_not_of(" \t\n\r");
    return str.substr(first, (last - first + 1));
}

void clearInputBuffer() {
    cin.clear();
    cin.ignore((numeric_limits<streamsize>::max)(), '\n');
}

void waitForEnter() {
    cout << "\n>> Tekan Enter untuk melanjutkan...";
    cin.clear();
    string temp;
    getline(cin, temp);
}

string formatTime(time_t t) {
    struct tm* timeinfo = localtime(&t);
    stringstream ss;
    ss << timeinfo->tm_mday << "/"
       << (timeinfo->tm_mon + 1) << "/"
       << (timeinfo->tm_year + 1900) << " "
       << setfill('0') << setw(2) << timeinfo->tm_hour << ":"
       << setfill('0') << setw(2) << timeinfo->tm_min;
    return ss.str();
}

time_t parseDate(string date) {
    struct tm timeinfo = {};
    stringstream ss(date);
    char delimiter;

    ss >> timeinfo.tm_mday >> delimiter
       >> timeinfo.tm_mon >> delimiter
       >> timeinfo.tm_year >> timeinfo.tm_hour >> delimiter >> timeinfo.tm_min;

    timeinfo.tm_mon -= 1;
    timeinfo.tm_year -= 1900;
    timeinfo.tm_sec = 0;

    return mktime(&timeinfo);
}

// ==================== NOTIFICATION FUNCTIONS ====================

void sendNotificationPopup(string title, string message, bool isUrgent) {
    cout << "\n========================================" << endl;
    cout << "   NOTIFIKASI: " << title << endl;
    cout << "========================================" << endl;
    cout << message << endl;
    cout << "========================================" << endl;

#ifdef _WIN32
    string fullMessage = message;
    UINT iconType = isUrgent ? MB_ICONWARNING : MB_ICONERROR;

    HWND hwnd = GetForegroundWindow();
    MessageBoxA(hwnd, fullMessage.c_str(), title.c_str(),
                MB_OK | iconType | MB_TOPMOST | MB_SETFOREGROUND | MB_SYSTEMMODAL);
#endif

#ifdef _WIN32
    Sleep(1000);
#else
    sleep(1);
#endif
}

void sendTimeBasedNotification(Task& t, string timeLabel, double minutesLeft) {
    string title = "DEADLINE MENDEKAT!";

    stringstream ss;
    ss << "========================================\n";
    ss << "Tugas: " << t.name << "\n";
    ss << "Mata Kuliah: " << t.course << "\n";
    ss << "========================================\n\n";

    if (timeLabel == "5 MENIT") {
        int remainingMins = (int)minutesLeft;
        int remainingSecs = (int)((minutesLeft - remainingMins) * 60);
        ss << "PERHATIAN!\n";
        ss << "Deadline tinggal " << remainingMins << " menit " << remainingSecs << " detik lagi!\n\n";
    } else if (timeLabel == "30 MENIT" || timeLabel == "1 JAM") {
        int remainingMins = (int)minutesLeft;
        ss << "PERINGATAN!\n";
        ss << "Deadline tinggal " << remainingMins << " menit lagi!\n\n";
    } else {
        int remainingHours = (int)(minutesLeft / 60);
        int remainingMins = (int)minutesLeft % 60;
        ss << "REMINDER!\n";
        ss << "Deadline tinggal " << remainingHours << " jam " << remainingMins << " menit lagi!\n\n";
    }

    ss << "Deadline: " << formatTime(t.deadline) << "\n";
    ss << "========================================\n";
    ss << "Segera selesaikan tugas Anda!";

    string message = ss.str();
    sendNotificationPopup(title, message, true);
}

void sendOverdueNotification(Task& t) {
    string title = "DEADLINE TERLEWAT!";

    stringstream ss;
    ss << "========================================\n";
    ss << "Tugas: " << t.name << "\n";
    ss << "Mata Kuliah: " << t.course << "\n";
    ss << "========================================\n\n";
    ss << "URGENT!\n";
    ss << "Deadline sudah terlewat!\n\n";
    ss << "Deadline: " << formatTime(t.deadline) << "\n";
    ss << "========================================\n";
    ss << "Harap segera menyelesaikan tugas ini!";

    string message = ss.str();
    sendNotificationPopup(title, message, false);
}

// ==================== NOTIFICATION MONITORING ====================

void checkSmartNotifications() {
    if (g_head == NULL) return;

    time_t now = time(NULL);
    DLLNode* current = g_head;
    bool notificationSent = false;

    while (current != NULL) {
        if (!current->data.completed) {
            double secondsLeft = difftime(current->data.deadline, now);
            double minutesLeft = secondsLeft / 60.0;

            Task& t = current->data;

            // Beri cooldown 15 detik antara notifikasi untuk task yang sama
            bool canNotify = (now - t.lastNotified) >= 15;

            if (minutesLeft <= 180 && minutesLeft > 60 && !t.notified3Hours && canNotify) {
                sendTimeBasedNotification(t, "3 JAM", minutesLeft);
                t.notified3Hours = true;
                t.lastNotified = now;
                notificationSent = true;
            }
            else if (minutesLeft <= 60 && minutesLeft > 30 && !t.notified1Hour && canNotify) {
                sendTimeBasedNotification(t, "1 JAM", minutesLeft);
                t.notified1Hour = true;
                t.lastNotified = now;
                notificationSent = true;
            }
            else if (minutesLeft <= 30 && minutesLeft > 5 && !t.notified30Min && canNotify) {
                sendTimeBasedNotification(t, "30 MENIT", minutesLeft);
                t.notified30Min = true;
                t.lastNotified = now;
                notificationSent = true;
            }
            else if (minutesLeft <= 5 && minutesLeft > 0 && !t.notified5Min && canNotify) {
                sendTimeBasedNotification(t, "5 MENIT", minutesLeft);
                t.notified5Min = true;
                t.lastNotified = now;
                notificationSent = true;
            }
            else if (secondsLeft <= 0 && !t.notifiedOverdue && canNotify) {
                sendOverdueNotification(t);
                t.notifiedOverdue = true;
                t.lastNotified = now;
                notificationSent = true;
            }
        }
        current = current->next;
    }

    // Jika notifikasi dikirim, beri jeda lebih lama sebelum check berikutnya
    if (notificationSent) {
#ifdef _WIN32
        Sleep(15000);
#else
        sleep(15);
#endif
    }
}

// ==================== BACKGROUND MONITORING THREAD ====================

#ifdef _WIN32
void monitorThreadFunction(void* param) {
    while (g_monitoringActive) {
        checkSmartNotifications();
        Sleep(30000); // 30 detik
    }
}
#else
void* monitorThreadFunction(void* param) {
    while (g_monitoringActive) {
        checkSmartNotifications();
        sleep(30); // 30 detik
    }
    return NULL;
}
#endif

void startBackgroundMonitor() {
    g_monitoringActive = true;
#ifdef _WIN32
    g_monitorThread = (HANDLE)_beginthread(monitorThreadFunction, 0, NULL);
#else
    pthread_create(&g_monitorThread, NULL, monitorThreadFunction, NULL);
#endif
}

void stopBackgroundMonitor() {
    g_monitoringActive = false;
#ifdef _WIN32
    Sleep(500);
#else
    usleep(500000);
#endif
}

// ==================== BST OPERATIONS ====================

BSTNode* createBSTNode(string key) {
    BSTNode* node = new BSTNode;
    node->key = key;
    node->left = NULL;
    node->right = NULL;
    return node;
}

void insertBST(BSTNode*& node, string key, int taskId) {
    if (node == NULL) {
        node = createBSTNode(key);
        node->taskIds.push_back(taskId);
    } else if (key < node->key) {
        insertBST(node->left, key, taskId);
    } else if (key > node->key) {
        insertBST(node->right, key, taskId);
    } else {
        node->taskIds.push_back(taskId);
    }
}

void deleteBSTTaskId(BSTNode* node, int taskId) {
    if (node == NULL) return;

    vector<int>::iterator it = find(node->taskIds.begin(), node->taskIds.end(), taskId);
    if (it != node->taskIds.end()) {
        node->taskIds.erase(it);
    }

    deleteBSTTaskId(node->left, taskId);
    deleteBSTTaskId(node->right, taskId);
}

void displayBSTInOrder(BSTNode* node) {
    if (node == NULL) return;

    displayBSTInOrder(node->left);

    if (!node->taskIds.empty()) {
        cout << "\n>> Kategori: " << node->key << " (" << node->taskIds.size() << " tugas)" << endl;
        for (size_t i = 0; i < node->taskIds.size(); i++) {
            int id = node->taskIds[i];
            if (g_taskIndex.find(id) != g_taskIndex.end()) {
                Task& t = g_taskIndex[id]->data;
                cout << "   - [ID:" << id << "] " << t.name;
                if (t.completed) cout << " [SELESAI]";
                cout << endl;
            }
        }
    }

    displayBSTInOrder(node->right);
}

void clearBST(BSTNode* node) {
    if (node == NULL) return;
    clearBST(node->left);
    clearBST(node->right);
    delete node;
}

// ==================== QUEUE OPERATIONS ====================

void enqueue(int taskId) {
    QueueNode* newNode = new QueueNode;
    newNode->taskId = taskId;
    newNode->next = NULL;

    if (g_queueRear == NULL) {
        g_queueFront = g_queueRear = newNode;
    } else {
        g_queueRear->next = newNode;
        g_queueRear = newNode;
    }
}

int dequeue() {
    if (g_queueFront == NULL) return -1;

    QueueNode* temp = g_queueFront;
    int taskId = temp->taskId;
    g_queueFront = g_queueFront->next;

    if (g_queueFront == NULL) g_queueRear = NULL;

    delete temp;
    return taskId;
}

void clearQueue() {
    while (g_queueFront != NULL) {
        QueueNode* temp = g_queueFront;
        g_queueFront = g_queueFront->next;
        delete temp;
    }
    g_queueRear = NULL;
}

// ==================== STACK OPERATIONS (UNDO/REDO) ====================

void pushUndo(string operation, Task task) {
    StackNode* newNode = new StackNode;
    newNode->operation = operation;
    newNode->taskSnapshot = task;
    newNode->next = g_undoStack;
    g_undoStack = newNode;
    g_undoStackSize++;

    if (g_undoStackSize > MAX_UNDO) {
        StackNode* temp = g_undoStack;
        for (int i = 0; i < MAX_UNDO - 1; i++) {
            temp = temp->next;
        }
        delete temp->next;
        temp->next = NULL;
        g_undoStackSize = MAX_UNDO;
    }

    while (g_redoStack != NULL) {
        StackNode* temp = g_redoStack;
        g_redoStack = g_redoStack->next;
        delete temp;
    }
    g_redoStackSize = 0;
}

void pushRedo(string operation, Task task) {
    StackNode* newNode = new StackNode;
    newNode->operation = operation;
    newNode->taskSnapshot = task;
    newNode->next = g_redoStack;
    g_redoStack = newNode;
    g_redoStackSize++;

    if (g_redoStackSize > MAX_REDO) {
        StackNode* temp = g_redoStack;
        for (int i = 0; i < MAX_REDO - 1; i++) {
            temp = temp->next;
        }
        delete temp->next;
        temp->next = NULL;
        g_redoStackSize = MAX_REDO;
    }
}

// ==================== DLL OPERATIONS ====================

DLLNode* createDLLNode(Task t) {
    DLLNode* node = new DLLNode;
    node->data = t;
    node->prev = NULL;
    node->next = NULL;
    return node;
}

void addTaskToDLL(Task newTask) {
    DLLNode* newNode = createDLLNode(newTask);

    if (g_head == NULL) {
        g_head = g_tail = newNode;
    } else {
        g_tail->next = newNode;
        newNode->prev = g_tail;
        g_tail = newNode;
    }

    g_taskIndex[newTask.id] = newNode;
}

void deleteTaskFromDLL(int id) {
    if (g_taskIndex.find(id) == g_taskIndex.end()) {
        cout << "DEBUG: Task ID " << id << " not found in index!" << endl;
        return;
    }

    DLLNode* node = g_taskIndex[id];

    // Debug info
    cout << "DEBUG: Deleting task ID " << id << " - " << node->data.name << endl;

    // Update pointers
    if (node->prev) {
        node->prev->next = node->next;
    } else {
        g_head = node->next; // If deleting head
    }

    if (node->next) {
        node->next->prev = node->prev;
    } else {
        g_tail = node->prev; // If deleting tail
    }

    // Remove from index
    g_taskIndex.erase(id);

    // Delete from BST
    deleteBSTTaskId(g_bstRoot, id);

    // Delete from queue
    QueueNode* current = g_queueFront;
    QueueNode* prev = NULL;
    while (current != NULL) {
        if (current->taskId == id) {
            if (prev == NULL) {
                g_queueFront = current->next;
            } else {
                prev->next = current->next;
            }
            if (current == g_queueRear) {
                g_queueRear = prev;
            }
            delete current;
            break;
        }
        prev = current;
        current = current->next;
    }

    delete node;
    cout << "DEBUG: Task ID " << id << " successfully deleted!" << endl;
}

void clearAllDLL() {
    DLLNode* current = g_head;
    while (current != NULL) {
        DLLNode* next = current->next;
        delete current;
        current = next;
    }
    g_head = g_tail = NULL;
    g_taskIndex.clear();
    clearBST(g_bstRoot);
    g_bstRoot = NULL;
    clearQueue();
}

// ==================== FILE HANDLING ====================

void saveToFile() {
    ofstream file("chronomind_data.txt");
    if (!file) return;

    file << g_taskCounter << endl;

    DLLNode* current = g_head;
    while (current != NULL) {
        Task& t = current->data;
        file << t.id << "|" << t.name << "|" << t.course << "|"
             << t.category << "|" << t.type << "|" << t.deadline << "|"
             << t.completed << "|" << t.createdAt << "|" << t.completedAt << "|"
             << t.lastNotified << "|" << t.notified3Hours << "|" << t.notified1Hour << "|"
             << t.notified30Min << "|" << t.notified5Min << "|" << t.notifiedOverdue << endl;
        current = current->next;
    }

    file.close();
}

void loadFromFile() {
    ifstream file("chronomind_data.txt");
    if (!file) return;

    file >> g_taskCounter;
    file.ignore();

    string line;
    while (getline(file, line)) {
        if (line.empty()) continue;

        stringstream ss(line);
        Task t;
        char delimiter;

        ss >> t.id >> delimiter;
        getline(ss, t.name, '|');
        getline(ss, t.course, '|');
        getline(ss, t.category, '|');
        getline(ss, t.type, '|');

        long long deadlineLL, createdAtLL, completedAtLL, lastNotifiedLL;
        ss >> deadlineLL >> delimiter >> t.completed >> delimiter
           >> createdAtLL >> delimiter >> completedAtLL >> delimiter >> lastNotifiedLL >> delimiter
           >> t.notified3Hours >> delimiter >> t.notified1Hour >> delimiter
           >> t.notified30Min >> delimiter >> t.notified5Min >> delimiter >> t.notifiedOverdue;

        t.deadline = (time_t)deadlineLL;
        t.createdAt = (time_t)createdAtLL;
        t.completedAt = (time_t)completedAtLL;
        t.lastNotified = (time_t)lastNotifiedLL;

        addTaskToDLL(t);

        string bstKey = t.course + "_" + t.category + "_" + t.type;
        insertBST(g_bstRoot, bstKey, t.id);

        time_t now = time(NULL);
        double daysUntil = difftime(t.deadline, now) / (60 * 60 * 24);
        if (!t.completed && daysUntil <= 7 && daysUntil >= 0) {
            enqueue(t.id);
        }

        if (t.completed) g_totalCompleted++;
    }

    file.close();
}

void cleanup() {
    stopBackgroundMonitor();
    DLLNode* current = g_head;
    while (current != NULL) {
        DLLNode* next = current->next;
        delete current;
        current = next;
    }

    clearBST(g_bstRoot);
    clearQueue();

    while (g_undoStack != NULL) {
        StackNode* temp = g_undoStack;
        g_undoStack = g_undoStack->next;
        delete temp;
    }

    while (g_redoStack != NULL) {
        StackNode* temp = g_redoStack;
        g_redoStack = g_redoStack->next;
        delete temp;
    }
}

// ==================== TASK OPERATIONS ====================

void addTask(string name, string course, string category, string type, time_t deadline) {
    // Validation
    name = trim(name);
    course = trim(course);
    category = trim(category);
    type = trim(type);

    if (name.empty() || course.empty() || category.empty() || type.empty()) {
        cout << "\n>> ERROR: Semua field harus diisi! Tidak boleh kosong." << endl;
        waitForEnter();
        return;
    }

    if (deadline <= 0) {
        cout << "\n>> ERROR: Format tanggal tidak valid!" << endl;
        waitForEnter();
        return;
    }

    Task newTask;
    newTask.id = ++g_taskCounter;
    newTask.name = name;
    newTask.course = course;
    newTask.category = category;
    newTask.type = type;
    newTask.deadline = deadline;
    newTask.completed = false;
    newTask.createdAt = time(NULL);
    newTask.completedAt = 0;
    newTask.lastNotified = 0;
    newTask.notified3Hours = false;
    newTask.notified1Hour = false;
    newTask.notified30Min = false;
    newTask.notified5Min = false;
    newTask.notifiedOverdue = false;

    addTaskToDLL(newTask);

    string bstKey = course + "_" + category + "_" + type;
    insertBST(g_bstRoot, bstKey, newTask.id);

    time_t now = time(NULL);
    double daysUntil = difftime(deadline, now) / (60 * 60 * 24);
    if (daysUntil <= 7 && daysUntil >= 0) {
        enqueue(newTask.id);
    }

    pushUndo("ADD", newTask);

    saveToFile();

    cout << "\n>> Tugas berhasil ditambahkan! ID: " << newTask.id << endl;
    cout << ">> Background monitor akan mengecek deadline secara otomatis." << endl;
    waitForEnter();
}

void deleteTask(int id) {
    cout << "DEBUG: Attempting to delete task ID " << id << endl;

    if (g_taskIndex.find(id) == g_taskIndex.end()) {
        cout << "\n>> ERROR: Tugas dengan ID " << id << " tidak ditemukan!" << endl;
        waitForEnter();
        return;
    }

    DLLNode* node = g_taskIndex[id];
    pushUndo("DELETE", node->data);

    deleteTaskFromDLL(id);

    saveToFile();

    cout << "\n>> Tugas berhasil dihapus dari seluruh database!" << endl;
    waitForEnter();
}

void deleteAllTasks() {
    if (g_head == NULL) {
        cout << "\n>> INFO: Tidak ada tugas untuk dihapus." << endl;
        waitForEnter();
        return;
    }

    cout << "\n>> PERINGATAN: Ini akan menghapus SEMUA tugas!" << endl;
    cout << ">> Data yang dihapus tidak bisa dikembalikan!" << endl;
    cout << ">> Apakah Anda yakin? (y/n): ";

    char confirm;
    cin >> confirm;
    clearInputBuffer();

    if (confirm == 'y' || confirm == 'Y') {
        clearAllDLL();
        g_taskCounter = 0;
        g_totalCompleted = 0;
        g_totalOverdue = 0;

        // Clear stacks
        while (g_undoStack != NULL) {
            StackNode* temp = g_undoStack;
            g_undoStack = g_undoStack->next;
            delete temp;
        }
        g_undoStackSize = 0;

        while (g_redoStack != NULL) {
            StackNode* temp = g_redoStack;
            g_redoStack = g_redoStack->next;
            delete temp;
        }
        g_redoStackSize = 0;

        saveToFile();

        cout << "\n>> Semua tugas berhasil dihapus!" << endl;
    } else {
        cout << "\n>> Penghapusan dibatalkan." << endl;
    }
    waitForEnter();
}

void editTask(int id, string field, string value) {
    if (g_taskIndex.find(id) == g_taskIndex.end()) {
        cout << "\n>> ERROR: Tugas dengan ID " << id << " tidak ditemukan!" << endl;
        waitForEnter();
        return;
    }

    value = trim(value);
    if (value.empty()) {
        cout << "\n>> ERROR: Nilai baru tidak boleh kosong!" << endl;
        waitForEnter();
        return;
    }

    DLLNode* node = g_taskIndex[id];
    pushUndo("EDIT", node->data);

    if (field == "name") {
        node->data.name = value;
    } else if (field == "course") {
        string oldCourse = node->data.course;
        node->data.course = value;

        string oldKey = oldCourse + "_" + node->data.category + "_" + node->data.type;
        string newKey = value + "_" + node->data.category + "_" + node->data.type;

        deleteBSTTaskId(g_bstRoot, id);
        insertBST(g_bstRoot, newKey, id);

    } else if (field == "category") {
        string oldCategory = node->data.category;
        node->data.category = value;

        string oldKey = node->data.course + "_" + oldCategory + "_" + node->data.type;
        string newKey = node->data.course + "_" + value + "_" + node->data.type;

        deleteBSTTaskId(g_bstRoot, id);
        insertBST(g_bstRoot, newKey, id);

    } else if (field == "type") {
        string oldType = node->data.type;
        node->data.type = value;

        string oldKey = node->data.course + "_" + node->data.category + "_" + oldType;
        string newKey = node->data.course + "_" + node->data.category + "_" + value;

        deleteBSTTaskId(g_bstRoot, id);
        insertBST(g_bstRoot, newKey, id);
    }

    saveToFile();

    cout << "\n>> Tugas berhasil diperbarui!" << endl;
    waitForEnter();
}

void markCompleted(int id) {
    if (g_taskIndex.find(id) == g_taskIndex.end()) {
        cout << "\n>> ERROR: Tugas dengan ID " << id << " tidak ditemukan!" << endl;
        waitForEnter();
        return;
    }

    DLLNode* node = g_taskIndex[id];

    if (!node->data.completed) {
        pushUndo("COMPLETE", node->data);
        node->data.completed = true;
        node->data.completedAt = time(NULL);
        g_totalCompleted++;

        saveToFile();

        cout << "\n>> Tugas ditandai selesai!" << endl;
    } else {
        cout << "\n>> INFO: Tugas sudah selesai sebelumnya." << endl;
    }
    waitForEnter();
}

void performUndo() {
    if (g_undoStack == NULL) {
        cout << "\n>> INFO: Tidak ada operasi yang bisa di-undo." << endl;
        waitForEnter();
        return;
    }

    StackNode* temp = g_undoStack;
    string op = temp->operation;
    Task task = temp->taskSnapshot;

    if (op == "ADD") {
        if (g_taskIndex.find(task.id) != g_taskIndex.end()) {
            pushRedo("ADD", g_taskIndex[task.id]->data);
            deleteTaskFromDLL(task.id);
        }
    } else if (op == "DELETE") {
        addTaskToDLL(task);
        string bstKey = task.course + "_" + task.category + "_" + task.type;
        insertBST(g_bstRoot, bstKey, task.id);
        pushRedo("DELETE", task);
    } else if (op == "EDIT" || op == "COMPLETE") {
        if (g_taskIndex.find(task.id) != g_taskIndex.end()) {
            pushRedo(op, g_taskIndex[task.id]->data);
            g_taskIndex[task.id]->data = task;
        }
    }

    g_undoStack = g_undoStack->next;
    delete temp;
    g_undoStackSize--;

    saveToFile();

    cout << "\n>> Undo berhasil! Operasi " << op << " dibatalkan." << endl;
    waitForEnter();
}

void performRedo() {
    if (g_redoStack == NULL) {
        cout << "\n>> INFO: Tidak ada operasi yang bisa di-redo." << endl;
        waitForEnter();
        return;
    }

    StackNode* temp = g_redoStack;
    string op = temp->operation;
    Task task = temp->taskSnapshot;

    if (op == "ADD") {
        if (g_taskIndex.find(task.id) != g_taskIndex.end()) {
            deleteTaskFromDLL(task.id);
        }
        addTaskToDLL(task);
        string bstKey = task.course + "_" + task.category + "_" + task.type;
        insertBST(g_bstRoot, bstKey, task.id);

    } else if (op == "DELETE") {
        if (g_taskIndex.find(task.id) != g_taskIndex.end()) {
            deleteTaskFromDLL(task.id);
        }
    } else if (op == "EDIT" || op == "COMPLETE") {
        if (g_taskIndex.find(task.id) != g_taskIndex.end()) {
            g_taskIndex[task.id]->data = task;
        }
    }

    g_redoStack = g_redoStack->next;
    delete temp;
    g_redoStackSize--;

    saveToFile();

    cout << "\n>> Redo berhasil! Operasi " << op << " diterapkan kembali." << endl;
    waitForEnter();
}

// ==================== DISPLAY FUNCTIONS ====================

void displayProgressBar(Task& t) {
    time_t now = time(NULL);
    double total = difftime(t.deadline, t.createdAt);
    double elapsed = difftime(now, t.createdAt);
    double progress = (elapsed / total) * 100.0;

    if (progress > 100) progress = 100;
    if (progress < 0) progress = 0;

    int filled = (int)(progress / 5);

    cout << "   Progress: [";
    for (int i = 0; i < 20; i++) {
        if (i < filled) cout << "#";
        else cout << "-";
    }
    cout << "] " << (int)progress << "% waktu berlalu" << endl;
}

void displayTaskDetail(Task& t) {
    cout << "\n>> [ID:" << t.id << "] " << t.name;
    if (t.completed) cout << " [SELESAI]";
    cout << endl;

    cout << "   Mata Kuliah: " << t.course << endl;
    cout << "   Kategori: " << t.category << " | Tipe: " << t.type << endl;

    time_t now = time(NULL);
    double minutesLeft = difftime(t.deadline, now) / 60.0;

    cout << "   Deadline: " << formatTime(t.deadline);

    if (!t.completed) {
        if (minutesLeft < 0) {
            double minutesPast = abs(minutesLeft);
            if (minutesPast < 60) {
                cout << " [TERLAMBAT " << (int)minutesPast << " menit!]";
            } else if (minutesPast < 1440) {
                cout << " [TERLAMBAT " << (int)(minutesPast/60) << " jam!]";
            } else {
                cout << " [TERLAMBAT " << (int)(minutesPast/1440) << " hari!]";
            }
        } else if (minutesLeft < 5) {
            cout << " [" << (int)minutesLeft << " MENIT LAGI!!!]";
        } else if (minutesLeft < 60) {
            cout << " [" << (int)minutesLeft << " menit lagi]";
        } else if (minutesLeft < 1440) {
            int hours = (int)(minutesLeft / 60);
            int mins = (int)minutesLeft % 60;
            cout << " (" << hours << " jam " << mins << " menit lagi)";
        } else {
            cout << " (" << (int)(minutesLeft/1440) << " hari lagi)";
        }
    }
    cout << endl;

    if (!t.completed) {
        displayProgressBar(t);
    }
}

void displayAllTasks() {
    if (g_head == NULL) {
        cout << "\n>> INFO: Belum ada tugas yang terdaftar" << endl;
        waitForEnter();
        return;
    }

    cout << "\n==========================================================" << endl;
    cout << "                  DAFTAR SEMUA TUGAS                     " << endl;
    cout << "==========================================================" << endl;

    DLLNode* current = g_head;
    while (current != NULL) {
        displayTaskDetail(current->data);
        current = current->next;
    }
    waitForEnter();
}

void displayBSTHierarchy() {
    if (g_bstRoot == NULL) {
        cout << "\n>> INFO: Belum ada tugas dalam hierarki." << endl;
        waitForEnter();
        return;
    }

    cout << "\n===========================================" << endl;
    cout << "        HIERARKI AKADEMIK (BST)           " << endl;
    cout << "===========================================" << endl;
    displayBSTInOrder(g_bstRoot);
    waitForEnter();
}

void displayPriorityQueue() {
    if (g_queueFront == NULL) {
        cout << "\n>> INFO: Tidak ada tugas dengan prioritas tinggi." << endl;
        waitForEnter();
        return;
    }

    cout << "\n===========================================" << endl;
    cout << "        PRIORITY QUEUE - URGENT TASKS      " << endl;
    cout << "===========================================" << endl;

    QueueNode* current = g_queueFront;
    int position = 1;

    while (current != NULL) {
        if (g_taskIndex.find(current->taskId) != g_taskIndex.end()) {
            Task& t = g_taskIndex[current->taskId]->data;
            time_t now = time(NULL);
            double minutesLeft = difftime(t.deadline, now) / 60.0;

            cout << "\n" << position << ". [ID:" << t.id << "] " << t.name << endl;
            cout << "   Mata Kuliah: " << t.course << endl;
            cout << "   Deadline: ";

            if (minutesLeft < 0) {
                double minutesPast = abs(minutesLeft);
                if (minutesPast < 60) {
                    cout << "OVERDUE (" << (int)minutesPast << " menit)";
                } else if (minutesPast < 1440) {
                    cout << "OVERDUE (" << (int)(minutesPast/60) << " jam)";
                } else {
                    cout << "OVERDUE (" << (int)(minutesPast/1440) << " hari)";
                }
            } else if (minutesLeft < 60) {
                cout << (int)minutesLeft << " MENIT lagi!";
            } else if (minutesLeft < 1440) {
                int hours = (int)(minutesLeft / 60);
                int mins = (int)minutesLeft % 60;
                cout << hours << " jam " << mins << " menit lagi";
            } else {
                cout << (int)(minutesLeft/1440) << " hari lagi";
            }
            cout << endl;

            position++;
        }
        current = current->next;
    }
    waitForEnter();
}

void displayWeeklyTimeline() {
    cout << "\n==========================================================" << endl;
    cout << "                   TIMELINE MINGGUAN                     " << endl;
    cout << "==========================================================" << endl;

    if (g_head == NULL) {
        cout << "\n>> INFO: Belum ada tugas untuk ditampilkan." << endl;
        waitForEnter();
        return;
    }

    time_t now = time(NULL);
    struct tm* now_tm = localtime(&now);

    map<int, vector<Task>> tasksByDay;

    // Kelompokkan task berdasarkan hari
    DLLNode* current = g_head;
    while (current != NULL) {
        if (!current->data.completed) {
            Task& t = current->data;
            struct tm* deadline_tm = localtime(&t.deadline);

            // Hitung selisih hari dari sekarang
            double daysDiff = difftime(t.deadline, now) / (60 * 60 * 24);

            // Hanya tampilkan task yang deadline-nya dalam 7 hari ke depan
            if (daysDiff >= -1 && daysDiff <= 7) {
                // Konversi deadline ke format YYYYMMDD untuk grouping
                int dayKey = (deadline_tm->tm_year + 1900) * 10000 +
                           (deadline_tm->tm_mon + 1) * 100 +
                           deadline_tm->tm_mday;

                tasksByDay[dayKey].push_back(t);
            }
        }
        current = current->next;
    }

    // Tampilkan timeline untuk 7 hari ke depan
    for (int day = 0; day <= 7; day++) {
        time_t targetDay = now + (day * 24 * 60 * 60);
        struct tm* target_tm = localtime(&targetDay);

        // Buat key untuk hari target
        int targetKey = (target_tm->tm_year + 1900) * 10000 +
                       (target_tm->tm_mon + 1) * 100 +
                       target_tm->tm_mday;

        cout << "\n>> ";
        if (day == 0) {
            cout << "HARI INI";
        } else if (day == 1) {
            cout << "BESOK";
        } else {
            cout << "Hari +" << day;
        }

        cout << " (" << target_tm->tm_mday << "/"
             << (target_tm->tm_mon + 1) << "/"
             << (target_tm->tm_year + 1900) << ")" << endl;

        // Cari task untuk hari ini
        if (tasksByDay.find(targetKey) != tasksByDay.end()) {
            vector<Task>& dayTasks = tasksByDay[targetKey];

            // Sort tasks by time untuk hari tersebut
            for (size_t i = 0; i < dayTasks.size(); i++) {
                for (size_t j = i + 1; j < dayTasks.size(); j++) {
                    if (dayTasks[i].deadline > dayTasks[j].deadline) {
                        Task temp = dayTasks[i];
                        dayTasks[i] = dayTasks[j];
                        dayTasks[j] = temp;
                    }
                }
            }

            // Tampilkan tasks untuk hari ini
            for (size_t i = 0; i < dayTasks.size(); i++) {
                Task& t = dayTasks[i];
                struct tm* deadline_tm = localtime(&t.deadline);

                cout << "   - [ID:" << t.id << "] " << t.name << " (" << t.course << ")";
                cout << " - " << setfill('0') << setw(2) << deadline_tm->tm_hour
                     << ":" << setfill('0') << setw(2) << deadline_tm->tm_min;
                cout << endl;
            }
        } else {
            cout << "   (Tidak ada deadline)" << endl;
        }
    }

    // Hitung total unique tasks dalam seminggu
    int totalTasks = 0;
    for (auto& day : tasksByDay) {
        totalTasks += day.second.size();
    }

    cout << "\n>> Total tugas minggu ini: " << totalTasks << endl;
    waitForEnter();
}

void displayStatistics() {
    int total = 0, pending = 0, completed = 0, overdue = 0;
    map<string, int> courseStats;
    vector<Task> allTasks;

    // Kumpulkan data dan hitung statistik
    DLLNode* current = g_head;
    time_t now = time(NULL);

    while (current != NULL) {
        total++;
        Task& t = current->data;
        allTasks.push_back(t);
        courseStats[t.course]++;

        if (t.completed) {
            completed++;
        } else {
            pending++;
            double minutesLeft = difftime(t.deadline, now) / 60.0;
            if (minutesLeft < 0) overdue++;
        }

        current = current->next;
    }

    cout << "\n===========================================" << endl;
    cout << "           STATISTIK AKADEMIK             " << endl;
    cout << "===========================================" << endl;

    cout << "\nRINGKASAN TUGAS:" << endl;
    cout << "   Total Tugas      : " << total << endl;
    cout << "   [SELESAI]        : " << completed << endl;
    cout << "   [PENDING]        : " << pending << endl;
    cout << "   [TERLAMBAT]      : " << overdue << endl;

    if (total > 0) {
        double completionRate = ((double)completed / total) * 100.0;
        cout << "\n   Tingkat Penyelesaian: " << fixed << setprecision(1) << completionRate << "%" << endl;

        // Progress Bar untuk Overall Completion
        cout << "   ";
        int filled = (int)(completionRate / 5);
        for (int i = 0; i < 20; i++) {
            if (i < filled) cout << "#";
            else cout << "-";
        }
        cout << " " << (int)completionRate << "%" << endl;
    }

    cout << "\nPROGRESS TUGAS PER MATA KULIAH:" << endl;
    for (map<string, int>::iterator it = courseStats.begin(); it != courseStats.end(); ++it) {
        string course = it->first;
        int courseTotal = it->second;
        int courseCompleted = 0;

        // Hitung tugas yang sudah selesai untuk mata kuliah ini
        for (size_t i = 0; i < allTasks.size(); i++) {
            if (allTasks[i].course == course && allTasks[i].completed) {
                courseCompleted++;
            }
        }

        double courseProgress = courseTotal > 0 ? ((double)courseCompleted / courseTotal) * 100.0 : 0;

        cout << "\n   " << course << ":" << endl;
        cout << "      " << courseCompleted << "/" << courseTotal << " tugas selesai";
        cout << " (" << fixed << setprecision(1) << courseProgress << "%)" << endl;

        // Progress Bar untuk setiap mata kuliah
        cout << "      ";
        int filled = (int)(courseProgress / 5);
        for (int i = 0; i < 20; i++) {
            if (i < filled) cout << "#";
            else cout << "-";
        }
        cout << " " << (int)courseProgress << "%" << endl;
    }

    cout << "\nDETAIL PROGRESS TUGAS:" << endl;
    if (allTasks.empty()) {
        cout << "   Tidak ada tugas terdaftar." << endl;
    } else {
        // Tampilkan progress untuk setiap tugas
        for (size_t i = 0; i < allTasks.size() && i < 10; i++) { // Batasi maksimal 10 tugas
            Task& t = allTasks[i];
            cout << "\n   [" << t.id << "] " << t.name;
            if (t.completed) {
                cout << "   SELESAI" << endl;
            } else {
                // Hitung progress berdasarkan waktu
                double totalTime = difftime(t.deadline, t.createdAt);
                double elapsedTime = difftime(now, t.createdAt);
                double progress = (elapsedTime / totalTime) * 100.0;

                if (progress > 100) progress = 100;
                if (progress < 0) progress = 0;

                cout << " - " << t.course << endl;
                cout << "      ";
                int filled = (int)(progress / 5);
                for (int j = 0; j < 20; j++) {
                    if (j < filled) cout << "#";
                    else cout << "-";
                }
                cout << " " << (int)progress << "% waktu berlalu" << endl;

                // Tampilkan status deadline
                double minutesLeft = difftime(t.deadline, now) / 60.0;
                if (minutesLeft < 0) {
                    cout << "         TERLAMBAT" << endl;
                } else if (minutesLeft < 1440) { // Kurang dari 1 hari
                    cout << "        DEKAT DEADLINE" << endl;
                }
            }
        }

        if (allTasks.size() > 10) {
            cout << "\n   ... dan " << (allTasks.size() - 10) << " tugas lainnya" << endl;
        }
    }

    cout << "\nKETERANGAN PROGRESS BAR:" << endl;
    cout << "   ## = Progress / Waktu berlalu" << endl;
    cout << "   -- = Sisa waktu / Tugas pending" << endl;
    waitForEnter();
}

void searchTask() {
    string keyword;
    cout << "\n>> Masukkan kata kunci (nama/mata kuliah): ";
    getline(cin, keyword);
    keyword = trim(keyword);

    if (keyword.empty()) {
        cout << "\n>> ERROR: Kata kunci tidak boleh kosong!" << endl;
        waitForEnter();
        return;
    }

    transform(keyword.begin(), keyword.end(), keyword.begin(), ::tolower);

    bool found = false;
    DLLNode* current = g_head;

    cout << "\n===========================================" << endl;
    cout << "            HASIL PENCARIAN               " << endl;
    cout << "===========================================" << endl;

    while (current != NULL) {
        string name = current->data.name;
        string course = current->data.course;
        transform(name.begin(), name.end(), name.begin(), ::tolower);
        transform(course.begin(), course.end(), course.begin(), ::tolower);

        if (name.find(keyword) != string::npos || course.find(keyword) != string::npos) {
            displayTaskDetail(current->data);
            found = true;
        }
        current = current->next;
    }

    if (!found) {
        cout << "\n>> INFO: Tidak ada tugas yang cocok dengan kata kunci \"" << keyword << "\"" << endl;
    }
    waitForEnter();
}

// ==================== MENU FUNCTIONS ====================

void displayMenu() {
    cout << "\n==========================================================" << endl;
    cout << "           CHRONOMIND - ACADEMIC TASK SYSTEM            " << endl;
    cout << "      Adaptive Academic Task Intelligence System        " << endl;
    cout << "==========================================================" << endl;
    cout << "\nMENU UTAMA:" << endl;
    cout << "  1. Tambah Tugas Baru" << endl;
    cout << "  2. Lihat Semua Tugas (Double Linked List)" << endl;
    cout << "  3. Lihat Hierarki Akademik (BST)" << endl;
    cout << "  4. Lihat Priority Queue (Urgent Tasks)" << endl;
    cout << "  5. Tandai Tugas Selesai" << endl;
    cout << "  6. Edit Tugas" << endl;
    cout << "  7. Hapus Tugas Berdasarkan ID" << endl;
    cout << "  8. Hapus SEMUA Tugas" << endl;
    cout << "  9. Undo Operasi Terakhir" << endl;
    cout << " 10. Redo Operasi Terakhir" << endl;
    cout << " 11. Lihat Statistik & Analytics" << endl;
    cout << " 12. Timeline Mingguan" << endl;
    cout << " 13. Cari Tugas" << endl;
    cout << " 14. Clear Terminal" << endl;
    cout << "  0. Keluar & Simpan" << endl;
    cout << "\n> Pilih menu: ";
}

int getValidChoice() {
    int choice;
    while (true) {
        if (cin >> choice) {
            clearInputBuffer();
            return choice;
        } else {
            cout << "\n>> ERROR: Input harus berupa angka!" << endl;
            cout << ">> Silakan masukkan pilihan menu: ";
            clearInputBuffer();
        }
    }
}

int getValidID() {
    int id;
    while (true) {
        if (cin >> id) {
            clearInputBuffer();
            return id;
        } else {
            cout << "\n>> ERROR: ID harus berupa angka!" << endl;
            cout << ">> Silakan masukkan ID: ";
            clearInputBuffer();
        }
    }
}

void handleAddTask() {
    string name, course, category, type, dateStr;
    cout << "\n>> Nama Tugas: ";
    getline(cin, name);
    cout << ">> Mata Kuliah: ";
    getline(cin, course);
    cout << ">> Kategori (Quiz/Tugas/Ujian/Proyek): ";
    getline(cin, category);
    cout << ">> Tipe (Individu/Kelompok): ";
    getline(cin, type);
    cout << ">> Deadline (DD/MM/YYYY HH:MM): ";
    getline(cin, dateStr);

    time_t deadline = parseDate(dateStr);
    addTask(name, course, category, type, deadline);
}

void handleMarkCompleted() {
    cout << "\n>> Masukkan ID tugas yang selesai: ";
    int id = getValidID();
    markCompleted(id);
}

void handleEditTask() {
    cout << "\n>> Masukkan ID tugas: ";
    int id = getValidID();
    cout << ">> Field yang diubah (name/course/category/type): ";
    string field;
    getline(cin, field);
    cout << ">> Nilai baru: ";
    string value;
    getline(cin, value);
    editTask(id, field, value);
}

void handleDeleteTask() {
    cout << "\n>> Masukkan ID tugas yang akan dihapus: ";
    int id = getValidID();
    deleteTask(id);
}

void handleClearTerminal() {
    clearTerminal();
    cout << "\n>> Terminal berhasil dibersihkan!" << endl;
    cout << ">> Kembali ke menu utama..." << endl;
    waitForEnter();
}

// ==================== MAIN ====================

int main() {
    loadFromFile();
    startBackgroundMonitor();

    cout << "\n>> ===== SELAMAT DATANG DI CHRONOMIND :)) =====" << endl;
    waitForEnter();

    int choice;
    do {
        displayMenu();
        choice = getValidChoice();

        switch (choice) {
            case 1:
                handleAddTask();
                break;
            case 2:
                displayAllTasks();
                break;
            case 3:
                displayBSTHierarchy();
                break;
            case 4:
                displayPriorityQueue();
                break;
            case 5:
                handleMarkCompleted();
                break;
            case 6:
                handleEditTask();
                break;
            case 7:
                handleDeleteTask();
                break;
            case 8:
                deleteAllTasks();
                break;
            case 9:
                performUndo();
                break;
            case 10:
                performRedo();
                break;
            case 11:
                displayStatistics();
                break;
            case 12:
                displayWeeklyTimeline();
                break;
            case 13:
                searchTask();
                break;
            case 14:
                handleClearTerminal();
                break;
            case 0:
                cout << "\n>> Menghentikan background monitor..." << endl;
                stopBackgroundMonitor();
                cout << ">> Menyimpan data..." << endl;
                saveToFile();
                cout << ">> Data berhasil disimpan.." << endl;
                cout << "\n>> Terima kasih telah menggunakan ChronoMind.. Have a great day :))" << endl;
                break;
            default:
                cout << "\n>> ERROR: Maaf pilihan tidak valid! Silakan pilih nomor 0-14." << endl;
                waitForEnter();
        }

    } while (choice != 0);

    cleanup();
    return 0;
}
