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

// ==================== DATA STRUCTURES ====================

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

// Double Linked List - Main database
DLLNode* g_head = NULL;
DLLNode* g_tail = NULL;
int g_taskCounter = 0;

// Binary Search Tree - Academic hierarchy
BSTNode* g_bstRoot = NULL;

// Queue - Deadline priority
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

// Index system for fast search
map<int, DLLNode*> g_taskIndex;

// Statistics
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

// Function to clear terminal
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
    cout << "\n>> Press Enter to continue...";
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
    cout << "   NOTIFICATION: " << title << endl;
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
    string title = "DEADLINE APPROACHING!";

    stringstream ss;
    ss << "========================================\n";
    ss << "Task: " << t.name << "\n";
    ss << "Course: " << t.course << "\n";
    ss << "========================================\n\n";

    if (timeLabel == "5 MINUTES") {
        int remainingMins = (int)minutesLeft;
        int remainingSecs = (int)((minutesLeft - remainingMins) * 60);
        ss << "WARNING!\n";
        ss << "Deadline in " << remainingMins << " minutes " << remainingSecs << " seconds!\n\n";
    } else if (timeLabel == "30 MINUTES" || timeLabel == "1 HOUR") {
        int remainingMins = (int)minutesLeft;
        ss << "ALERT!\n";
        ss << "Deadline in " << remainingMins << " minutes!\n\n";
    } else {
        int remainingHours = (int)(minutesLeft / 60);
        int remainingMins = (int)minutesLeft % 60;
        ss << "REMINDER!\n";
        ss << "Deadline in " << remainingHours << " hours " << remainingMins << " minutes!\n\n";
    }

    ss << "Deadline: " << formatTime(t.deadline) << "\n";
    ss << "========================================\n";
    ss << "Complete your task immediately!";

    string message = ss.str();
    sendNotificationPopup(title, message, true);
}

void sendOverdueNotification(Task& t) {
    string title = "DEADLINE OVERDUE!";

    stringstream ss;
    ss << "========================================\n";
    ss << "Task: " << t.name << "\n";
    ss << "Course: " << t.course << "\n";
    ss << "========================================\n\n";
    ss << "URGENT!\n";
    ss << "Deadline has passed!\n\n";
    ss << "Deadline: " << formatTime(t.deadline) << "\n";
    ss << "========================================\n";
    ss << "Please complete this task immediately!";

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

            // 15-second cooldown between notifications for the same task
            bool canNotify = (now - t.lastNotified) >= 15;

            if (minutesLeft <= 180 && minutesLeft > 60 && !t.notified3Hours && canNotify) {
                sendTimeBasedNotification(t, "3 HOURS", minutesLeft);
                t.notified3Hours = true;
                t.lastNotified = now;
                notificationSent = true;
            }
            else if (minutesLeft <= 60 && minutesLeft > 30 && !t.notified1Hour && canNotify) {
                sendTimeBasedNotification(t, "1 HOUR", minutesLeft);
                t.notified1Hour = true;
                t.lastNotified = now;
                notificationSent = true;
            }
            else if (minutesLeft <= 30 && minutesLeft > 5 && !t.notified30Min && canNotify) {
                sendTimeBasedNotification(t, "30 MINUTES", minutesLeft);
                t.notified30Min = true;
                t.lastNotified = now;
                notificationSent = true;
            }
            else if (minutesLeft <= 5 && minutesLeft > 0 && !t.notified5Min && canNotify) {
                sendTimeBasedNotification(t, "5 MINUTES", minutesLeft);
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

    // If notification sent, wait longer before next check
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
        Sleep(30000); // 30 seconds
    }
}
#else
void* monitorThreadFunction(void* param) {
    while (g_monitoringActive) {
        checkSmartNotifications();
        sleep(30); // 30 seconds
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
        cout << "\n>> Category: " << node->key << " (" << node->taskIds.size() << " tasks)" << endl;
        for (size_t i = 0; i < node->taskIds.size(); i++) {
            int id = node->taskIds[i];
            if (g_taskIndex.find(id) != g_taskIndex.end()) {
                Task& t = g_taskIndex[id]->data;
                cout << "   - [ID:" << id << "] " << t.name;
                if (t.completed) cout << " [COMPLETED]";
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
        cout << "\n>> ERROR: All fields must be filled! Cannot be empty." << endl;
        waitForEnter();
        return;
    }

    if (deadline <= 0) {
        cout << "\n>> ERROR: Invalid date format!" << endl;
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

    cout << "\n>> Task successfully added! ID: " << newTask.id << endl;
    cout << ">> Background monitor will check deadlines automatically." << endl;
    waitForEnter();
}

void deleteTask(int id) {
    cout << "DEBUG: Attempting to delete task ID " << id << endl;

    if (g_taskIndex.find(id) == g_taskIndex.end()) {
        cout << "\n>> ERROR: Task with ID " << id << " not found!" << endl;
        waitForEnter();
        return;
    }

    DLLNode* node = g_taskIndex[id];
    pushUndo("DELETE", node->data);

    deleteTaskFromDLL(id);

    saveToFile();

    cout << "\n>> Task successfully deleted from entire database!" << endl;
    waitForEnter();
}

void deleteAllTasks() {
    if (g_head == NULL) {
        cout << "\n>> INFO: No tasks to delete." << endl;
        waitForEnter();
        return;
    }

    cout << "\n>> WARNING: This will delete ALL tasks!" << endl;
    cout << ">> Deleted data cannot be recovered!" << endl;
    cout << ">> Are you sure? (y/n): ";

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

        cout << "\n>> All tasks successfully deleted!" << endl;
    } else {
        cout << "\n>> Deletion cancelled." << endl;
    }
    waitForEnter();
}

void editTask(int id, string field, string value) {
    if (g_taskIndex.find(id) == g_taskIndex.end()) {
        cout << "\n>> ERROR: Task with ID " << id << " not found!" << endl;
        waitForEnter();
        return;
    }

    value = trim(value);
    if (value.empty()) {
        cout << "\n>> ERROR: New value cannot be empty!" << endl;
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

    cout << "\n>> Task successfully updated!" << endl;
    waitForEnter();
}

void markCompleted(int id) {
    if (g_taskIndex.find(id) == g_taskIndex.end()) {
        cout << "\n>> ERROR: Task with ID " << id << " not found!" << endl;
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

        cout << "\n>> Task marked as completed!" << endl;
    } else {
        cout << "\n>> INFO: Task was already completed." << endl;
    }
    waitForEnter();
}

void performUndo() {
    if (g_undoStack == NULL) {
        cout << "\n>> INFO: No operations to undo." << endl;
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

    cout << "\n>> Undo successful! Operation " << op << " cancelled." << endl;
    waitForEnter();
}

void performRedo() {
    if (g_redoStack == NULL) {
        cout << "\n>> INFO: No operations to redo." << endl;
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

    cout << "\n>> Redo successful! Operation " << op << " reapplied." << endl;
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
    cout << "] " << (int)progress << "% time elapsed" << endl;
}

void displayTaskDetail(Task& t) {
    cout << "\n>> [ID:" << t.id << "] " << t.name;
    if (t.completed) cout << " [COMPLETED]";
    cout << endl;

    cout << "   Course: " << t.course << endl;
    cout << "   Category: " << t.category << " | Type: " << t.type << endl;

    time_t now = time(NULL);
    double minutesLeft = difftime(t.deadline, now) / 60.0;

    cout << "   Deadline: " << formatTime(t.deadline);

    if (!t.completed) {
        if (minutesLeft < 0) {
            double minutesPast = abs(minutesLeft);
            if (minutesPast < 60) {
                cout << " [OVERDUE " << (int)minutesPast << " minutes!]";
            } else if (minutesPast < 1440) {
                cout << " [OVERDUE " << (int)(minutesPast/60) << " hours!]";
            } else {
                cout << " [OVERDUE " << (int)(minutesPast/1440) << " days!]";
            }
        } else if (minutesLeft < 5) {
            cout << " [" << (int)minutesLeft << " MINUTES LEFT!!!]";
        } else if (minutesLeft < 60) {
            cout << " [" << (int)minutesLeft << " minutes left]";
        } else if (minutesLeft < 1440) {
            int hours = (int)(minutesLeft / 60);
            int mins = (int)minutesLeft % 60;
            cout << " (" << hours << " hours " << mins << " minutes left)";
        } else {
            cout << " (" << (int)(minutesLeft/1440) << " days left)";
        }
    }
    cout << endl;

    if (!t.completed) {
        displayProgressBar(t);
    }
}

void displayAllTasks() {
    if (g_head == NULL) {
        cout << "\n>> INFO: No tasks registered yet" << endl;
        waitForEnter();
        return;
    }

    cout << "\n==========================================================" << endl;
    cout << "                  ALL TASKS LIST                     " << endl;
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
        cout << "\n>> INFO: No tasks in hierarchy." << endl;
        waitForEnter();
        return;
    }

    cout << "\n===========================================" << endl;
    cout << "        ACADEMIC HIERARCHY (BST)           " << endl;
    cout << "===========================================" << endl;
    displayBSTInOrder(g_bstRoot);
    waitForEnter();
}

void displayPriorityQueue() {
    if (g_queueFront == NULL) {
        cout << "\n>> INFO: No high priority tasks." << endl;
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
            cout << "   Course: " << t.course << endl;
            cout << "   Deadline: ";

            if (minutesLeft < 0) {
                double minutesPast = abs(minutesLeft);
                if (minutesPast < 60) {
                    cout << "OVERDUE (" << (int)minutesPast << " minutes)";
                } else if (minutesPast < 1440) {
                    cout << "OVERDUE (" << (int)(minutesPast/60) << " hours)";
                } else {
                    cout << "OVERDUE (" << (int)(minutesPast/1440) << " days)";
                }
            } else if (minutesLeft < 60) {
                cout << (int)minutesLeft << " MINUTES left!";
            } else if (minutesLeft < 1440) {
                int hours = (int)(minutesLeft / 60);
                int mins = (int)minutesLeft % 60;
                cout << hours << " hours " << mins << " minutes left";
            } else {
                cout << (int)(minutesLeft/1440) << " days left";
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
    cout << "                   WEEKLY TIMELINE                     " << endl;
    cout << "==========================================================" << endl;

    if (g_head == NULL) {
        cout << "\n>> INFO: No tasks to display." << endl;
        waitForEnter();
        return;
    }

    time_t now = time(NULL);
    struct tm* now_tm = localtime(&now);

    map<int, vector<Task>> tasksByDay;

    // Group tasks by day
    DLLNode* current = g_head;
    while (current != NULL) {
        if (!current->data.completed) {
            Task& t = current->data;
            struct tm* deadline_tm = localtime(&t.deadline);

            // Calculate days difference from now
            double daysDiff = difftime(t.deadline, now) / (60 * 60 * 24);

            // Only show tasks with deadlines within next 7 days
            if (daysDiff >= -1 && daysDiff <= 7) {
                // Convert deadline to YYYYMMDD format for grouping
                int dayKey = (deadline_tm->tm_year + 1900) * 10000 +
                           (deadline_tm->tm_mon + 1) * 100 +
                           deadline_tm->tm_mday;

                tasksByDay[dayKey].push_back(t);
            }
        }
        current = current->next;
    }

    // Display timeline for next 7 days
    for (int day = 0; day <= 7; day++) {
        time_t targetDay = now + (day * 24 * 60 * 60);
        struct tm* target_tm = localtime(&targetDay);

        // Create key for target day
        int targetKey = (target_tm->tm_year + 1900) * 10000 +
                       (target_tm->tm_mon + 1) * 100 +
                       target_tm->tm_mday;

        cout << "\n>> ";
        if (day == 0) {
            cout << "TODAY";
        } else if (day == 1) {
            cout << "TOMORROW";
        } else {
            cout << "Day +" << day;
        }

        cout << " (" << target_tm->tm_mday << "/"
             << (target_tm->tm_mon + 1) << "/"
             << (target_tm->tm_year + 1900) << ")" << endl;

        // Find tasks for this day
        if (tasksByDay.find(targetKey) != tasksByDay.end()) {
            vector<Task>& dayTasks = tasksByDay[targetKey];

            // Sort tasks by time for this day
            for (size_t i = 0; i < dayTasks.size(); i++) {
                for (size_t j = i + 1; j < dayTasks.size(); j++) {
                    if (dayTasks[i].deadline > dayTasks[j].deadline) {
                        Task temp = dayTasks[i];
                        dayTasks[i] = dayTasks[j];
                        dayTasks[j] = temp;
                    }
                }
            }

            // Display tasks for this day
            for (size_t i = 0; i < dayTasks.size(); i++) {
                Task& t = dayTasks[i];
                struct tm* deadline_tm = localtime(&t.deadline);

                cout << "   - [ID:" << t.id << "] " << t.name << " (" << t.course << ")";
                cout << " - " << setfill('0') << setw(2) << deadline_tm->tm_hour
                     << ":" << setfill('0') << setw(2) << deadline_tm->tm_min;
                cout << endl;
            }
        } else {
            cout << "   (No deadlines)" << endl;
        }
    }

    // Count total unique tasks within a week
    int totalTasks = 0;
    for (auto& day : tasksByDay) {
        totalTasks += day.second.size();
    }

    cout << "\n>> Total tasks this week: " << totalTasks << endl;
    waitForEnter();
}

void displayStatistics() {
    int total = 0, pending = 0, completed = 0, overdue = 0;
    map<string, int> courseStats;
    vector<Task> allTasks;

    // Collect data and calculate statistics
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
    cout << "           ACADEMIC STATISTICS             " << endl;
    cout << "===========================================" << endl;

    cout << "\nTASK SUMMARY:" << endl;
    cout << "   Total Tasks      : " << total << endl;
    cout << "   [COMPLETED]      : " << completed << endl;
    cout << "   [PENDING]        : " << pending << endl;
    cout << "   [OVERDUE]        : " << overdue << endl;

    if (total > 0) {
        double completionRate = ((double)completed / total) * 100.0;
        cout << "\n   Completion Rate: " << fixed << setprecision(1) << completionRate << "%" << endl;

        // Progress Bar for Overall Completion
        cout << "   ";
        int filled = (int)(completionRate / 5);
        for (int i = 0; i < 20; i++) {
            if (i < filled) cout << "#";
            else cout << "-";
        }
        cout << " " << (int)completionRate << "%" << endl;
    }

    cout << "\nTASK PROGRESS PER COURSE:" << endl;
    for (map<string, int>::iterator it = courseStats.begin(); it != courseStats.end(); ++it) {
        string course = it->first;
        int courseTotal = it->second;
        int courseCompleted = 0;

        // Count completed tasks for this course
        for (size_t i = 0; i < allTasks.size(); i++) {
            if (allTasks[i].course == course && allTasks[i].completed) {
                courseCompleted++;
            }
        }

        double courseProgress = courseTotal > 0 ? ((double)courseCompleted / courseTotal) * 100.0 : 0;

        cout << "\n   " << course << ":" << endl;
        cout << "      " << courseCompleted << "/" << courseTotal << " tasks completed";
        cout << " (" << fixed << setprecision(1) << courseProgress << "%)" << endl;

        // Progress Bar for each course
        cout << "      ";
        int filled = (int)(courseProgress / 5);
        for (int i = 0; i < 20; i++) {
            if (i < filled) cout << "#";
            else cout << "-";
        }
        cout << " " << (int)courseProgress << "%" << endl;
    }

    cout << "\nDETAILED TASK PROGRESS:" << endl;
    if (allTasks.empty()) {
        cout << "   No tasks registered." << endl;
    } else {
        // Display progress for each task
        for (size_t i = 0; i < allTasks.size() && i < 10; i++) { // Limit to 10 tasks
            Task& t = allTasks[i];
            cout << "\n   [" << t.id << "] " << t.name;
            if (t.completed) {
                cout << "   COMPLETED" << endl;
            } else {
                // Calculate progress based on time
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
                cout << " " << (int)progress << "% time elapsed" << endl;

                // Display deadline status
                double minutesLeft = difftime(t.deadline, now) / 60.0;
                if (minutesLeft < 0) {
                    cout << "         OVERDUE" << endl;
                } else if (minutesLeft < 1440) { // Less than 1 day
                    cout << "        DEADLINE APPROACHING" << endl;
                }
            }
        }

        if (allTasks.size() > 10) {
            cout << "\n   ... and " << (allTasks.size() - 10) << " more tasks" << endl;
        }
    }

    cout << "\nPROGRESS BAR LEGEND:" << endl;
    cout << "   ## = Progress / Time elapsed" << endl;
    cout << "   -- = Remaining time / Pending tasks" << endl;
    waitForEnter();
}

void searchTask() {
    string keyword;
    cout << "\n>> Enter keyword (name/course): ";
    getline(cin, keyword);
    keyword = trim(keyword);

    if (keyword.empty()) {
        cout << "\n>> ERROR: Keyword cannot be empty!" << endl;
        waitForEnter();
        return;
    }

    transform(keyword.begin(), keyword.end(), keyword.begin(), ::tolower);

    bool found = false;
    DLLNode* current = g_head;

    cout << "\n===========================================" << endl;
    cout << "            SEARCH RESULTS               " << endl;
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
        cout << "\n>> INFO: No tasks matching keyword \"" << keyword << "\"" << endl;
    }
    waitForEnter();
}

// ==================== MENU FUNCTIONS ====================

void displayMenu() {
    cout << "\n==========================================================" << endl;
    cout << "           CHRONOMIND - ACADEMIC TASK SYSTEM            " << endl;
    cout << "      Adaptive Academic Task Intelligence System        " << endl;
    cout << "==========================================================" << endl;
    cout << "\nMAIN MENU:" << endl;
    cout << "  1. Add New Task" << endl;
    cout << "  2. View All Tasks (Double Linked List)" << endl;
    cout << "  3. View Academic Hierarchy (BST)" << endl;
    cout << "  4. View Priority Queue (Urgent Tasks)" << endl;
    cout << "  5. Mark Task as Completed" << endl;
    cout << "  6. Edit Task" << endl;
    cout << "  7. Delete Task by ID" << endl;
    cout << "  8. Delete ALL Tasks" << endl;
    cout << "  9. Undo Last Operation" << endl;
    cout << " 10. Redo Last Operation" << endl;
    cout << " 11. View Statistics & Analytics" << endl;
    cout << " 12. Weekly Timeline" << endl;
    cout << " 13. Search Task" << endl;
    cout << " 14. Clear Terminal" << endl;
    cout << "  0. Exit & Save" << endl;
    cout << "\n> Select menu: ";
}

int getValidChoice() {
    int choice;
    while (true) {
        if (cin >> choice) {
            clearInputBuffer();
            return choice;
        } else {
            cout << "\n>> ERROR: Input must be a number!" << endl;
            cout << ">> Please enter menu choice: ";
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
            cout << "\n>> ERROR: ID must be a number!" << endl;
            cout << ">> Please enter ID: ";
            clearInputBuffer();
        }
    }
}

void handleAddTask() {
    string name, course, category, type, dateStr;
    cout << "\n>> Task Name: ";
    getline(cin, name);
    cout << ">> Course: ";
    getline(cin, course);
    cout << ">> Category (Quiz/Assignment/Exam/Project): ";
    getline(cin, category);
    cout << ">> Type (Individual/Group): ";
    getline(cin, type);
    cout << ">> Deadline (DD/MM/YYYY HH:MM): ";
    getline(cin, dateStr);

    time_t deadline = parseDate(dateStr);
    addTask(name, course, category, type, deadline);
}

void handleMarkCompleted() {
    cout << "\n>> Enter task ID to mark as completed: ";
    int id = getValidID();
    markCompleted(id);
}

void handleEditTask() {
    cout << "\n>> Enter task ID: ";
    int id = getValidID();
    cout << ">> Field to change (name/course/category/type): ";
    string field;
    getline(cin, field);
    cout << ">> New value: ";
    string value;
    getline(cin, value);
    editTask(id, field, value);
}

void handleDeleteTask() {
    cout << "\n>> Enter task ID to delete: ";
    int id = getValidID();
    deleteTask(id);
}

void handleClearTerminal() {
    clearTerminal();
    cout << "\n>> Terminal successfully cleared!" << endl;
    cout << ">> Returning to main menu..." << endl;
    waitForEnter();
}

// ==================== MAIN ====================

int main() {
    loadFromFile();
    startBackgroundMonitor();

    cout << "\n>> ===== WELCOME TO CHRONOMIND :)) =====" << endl;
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
                cout << "\n>> Stopping background monitor..." << endl;
                stopBackgroundMonitor();
                cout << ">> Saving data..." << endl;
                saveToFile();
                cout << ">> Data successfully saved.." << endl;
                cout << "\n>> Thank you for using ChronoMind.. Have a great day :))" << endl;
                break;
            default:
                cout << "\n>> ERROR: Invalid choice! Please select 0-14." << endl;
                waitForEnter();
        }

    } while (choice != 0);

    cleanup();
    return 0;
}