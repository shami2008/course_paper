#include <windows.h>
#include <iostream>
#include <fstream>
#include <string>
#include <sstream>
#include <iomanip>
#include <conio.h>
#include <clocale>
#include <cstdio>
#include <locale.h>

using namespace std;

// 1. КЛАВИШИ УПРАВЛЕНИЯ
// Искусственные коды для клавиш, которые не помещаются в один байт (стрелки, F1, Shift+Tab).
// Значения 1001+ выбраны так, чтобы не пересекаться с реальными ASCII-кодами.
enum Key {
    ENTER_KEY = 13,
    ESC_KEY = 27,
    TAB_KEY = 9,
    BACKSPACE_KEY = 8,
    UP_KEY = 1001,
    DOWN_KEY = 1002,
    F1_KEY = 1003,
    SHIFT_TAB_KEY = 1004,
    OTHER_KEY = 1005
};

// Читает одно нажатие без ожидания Enter.
// Спецклавиши в Windows приходят двумя байтами: сначала 0 или 224, затем реальный код,
// поэтому при первом байте-префиксе читаем второй и переводим его в наш enum.
int getKey() {
    int key = _getwch();
    if (key == 0 || key == 224) {
        key = _getwch();
        switch (key) {
        case 72: return UP_KEY;        // стрелка вверх
        case 80: return DOWN_KEY;      // стрелка вниз
        case 59: return F1_KEY;        // F1
        case 15: return SHIFT_TAB_KEY; // Shift+Tab
        default: return OTHER_KEY;     // прочие спецклавиши
        }
    }
    return key; // обычный символ: буква, цифра, Enter, Esc, Tab, Backspace
}

// Очистка экрана командой Windows.
void clearScreen() {
    system("cls");
}

// 2. СТРУКТУРЫ ДАННЫХ
// Кандидат: имя и число поданных за него голосов.
struct Candidate {
    string name;
    int votes;
};

// Избиратель: уникальный номер, имя, факт голосования и за кого голосовал.
// votedFor хранит имя кандидата, чтобы при загрузке можно было пересчитать голоса.
struct Voter {
    string id;
    string name;
    bool hasVoted;
    string votedFor;
};

// 3. СПРАВКА
// Универсальный экран помощи: заголовок, текст ситуации и список горячих клавиш.
// Вызывается по F1 из любого места программы, поэтому message передаётся параметром.
void showHelp(const string& message) {
    std::cout << "\n========== СПРАВКА F1 ==========\n";
    std::cout << message << "\n\n";
    std::cout << "Enter - подтверждение\n";
    std::cout << "Esc - отмена / возврат\n";
    std::cout << "Tab - следующее поле\n";
    std::cout << "Shift+Tab - предыдущее поле\n";
    std::cout << "Backspace - удалить символ\n";
    std::cout << "F1 - справка\n";
    std::cout << "================================\n";
}

// Пауза после действия: пользователь должен увидеть результат и сам вернуться в меню.
// Enter и Esc равнозначны, F1 снова показывает справку, остальные клавиши игнорируются.
void waitForMenu() {
    std::cout << "\nНажмите Enter или Esc для возврата в меню.\n";
    while (true) {
        int key = getKey();
        if (key == ENTER_KEY || key == ESC_KEY) {
            return;
        }
        if (key == F1_KEY) {
            showHelp("Enter или Esc возвращают в главное меню.");
        }
    }
}

// 4. МНОГОПОЛЬНЫЙ ВВОД
// Перекодирует широкую строку (UTF-16) в UTF-8 для хранения в std::string и вывода.
// Сначала узнаём нужный размер буфера, затем выделяем строку и заполняем её.
string wideToUtf8(const wstring& text) {
    if (text.empty()) {
        return "";
    }
    int size = WideCharToMultiByte(
        CP_UTF8, 0, text.c_str(), (int)text.size(),
        nullptr, 0, nullptr, nullptr
    );
    string result(size, '\0');
    WideCharToMultiByte(
        CP_UTF8, 0, text.c_str(), (int)text.size(),
        &result[0], size, nullptr, nullptr
    );
    return result;
}

// Универсальная форма с несколькими полями.
// Ввод идёт в wstring (Unicode), чтобы корректно принимать кириллицу,
// а наружу возвращается уже UTF-8 через values[].
// Возвращает true, если форма заполнена и подтверждена, false — если отменена.
bool readForm(const string prompts[],
              string values[],
              int fieldCount,
              const string& help) {
    // Временное хранилище введённых символов в Unicode.
    wstring wideValues[10];
    if (fieldCount > 10) {
        return false; // защита от переполнения фиксированного массива
    }
    int current = 0; // индекс активного поля
    while (true) {
        clearScreen();
        std::cout << "========== ЗАПОЛНЕНИЕ ФОРМЫ ==========\n\n";
        // Рисуем все поля: активное помечаем стрелкой и подчёркиванием-курсором.
        for (int i = 0; i < fieldCount; i++) {
            std::cout << (i == current ? "» " : "   ");
            std::cout << prompts[i] << ": "
                 << wideToUtf8(wideValues[i]);
            if (i == current) {
                std::cout << "_";
            }
            std::cout << "\n";
        }
        std::cout << "\nTab / Shift+Tab - переключение полей\n";
        std::cout << "Enter - подтверждение\n";
        std::cout << "Esc - отмена\n";
        std::cout << "F1 - справка\n";
        int key = getKey();
        // Отмена всей формы.
        if (key == ESC_KEY) {
            std::cout << "\nДействие отменено.\n";
            return false;
        }
        // Контекстная справка: ждём любую клавишу, чтобы вернуться к форме.
        if (key == F1_KEY) {
            showHelp(help);
            std::cout << "\nНажмите любую клавишу.";
            getKey();
        }
        // Переход к следующему полю по кругу.
        else if (key == TAB_KEY) {
            current = (current + 1) % fieldCount;
        }
        // Переход к предыдущему полю; +fieldCount защищает от отрицательного индекса.
        else if (key == SHIFT_TAB_KEY) {
            current = (current - 1 + fieldCount) % fieldCount;
        }
        // Enter: проверить поле и либо перейти дальше, либо завершить форму.
        else if (key == ENTER_KEY) {
            if (wideValues[current].empty()) {
                std::cout << "\nПоле обязательно для заполнения!";
                getKey();
            }
            else if (current == fieldCount - 1) {
                // Последнее поле заполнено — конвертируем всё в UTF-8 и возвращаем.
                for (int i = 0; i < fieldCount; i++) {
                    values[i] = wideToUtf8(wideValues[i]);
                }
                return true;
            }
            else {
                current++; // обычный переход к следующему полю
            }
        }
        // Backspace удаляет последний введённый символ текущего поля.
        else if (key == BACKSPACE_KEY) {
            if (!wideValues[current].empty()) {
                wideValues[current].pop_back();
            }
        }
        // Любой печатный Unicode-символ добавляется в текущее поле.
        // Суррогатные коды 0xD800..0xDFFF в одиночку невалидны и пропускаются.
        else if (key >= 32 && key <= 0xFFFF &&
                 !(key >= 0xD800 && key <= 0xDFFF)) {
            wideValues[current] += static_cast<wchar_t>(key);
        }
    }
}

// 5. КЛАСС СИСТЕМЫ ГОЛОСОВАНИЯ
// Инкапсулирует всё состояние выборов: массивы кандидатов и избирателей,
// их размеры и работу с файлом. Память выделяется вручную через new[]/delete[].
class Election {
private:
    Candidate* candidates;
    Voter* voters;
    int candidateCount;
    int voterCount;
    int candidateCapacity; // сколько элементов реально выделено
    int voterCapacity;
    const string FILE_NAME = "election_data.txt";

    // Удваивает вместимость массива кандидатов и копирует старые данные.
    void resizeCandidates() {
        candidateCapacity *= 2;
        Candidate* temp =
            new Candidate[candidateCapacity];
        for (int i = 0; i < candidateCount; i++) {
            temp[i] = candidates[i];
        }
        delete[] candidates;
        candidates = temp;
    }

    // Удваивает вместимость массива избирателей и копирует старые данные.
    void resizeVoters() {
        voterCapacity *= 2;
        Voter* temp = new Voter[voterCapacity];
        for (int i = 0; i < voterCount; i++) {
            temp[i] = voters[i];
        }
        delete[] voters;
        voters = temp;
    }

    // Добавляет кандидата в конец массива, при необходимости расширяя его.
    void appendCandidate(const string& name) {
        if (candidateCount == candidateCapacity) {
            resizeCandidates();
        }
        candidates[candidateCount].name = name;
        candidates[candidateCount].votes = 0;
        candidateCount++;
    }

    // Добавляет избирателя в конец массива, при необходимости расширяя его.
    void appendVoter(const Voter& voter) {
        if (voterCount == voterCapacity) {
            resizeVoters();
        }
        voters[voterCount] = voter;
        voterCount++;
    }

    // Проверяет, что имя непустое и не содержит символов, ломающих формат файла.
    bool validName(const string& name) const {
        return !name.empty() &&
            name.find(';') == string::npos &&
            name.find('\n') == string::npos &&
            name.find('\r') == string::npos;
    }

public:
    // Создаёт пустые массивы небольшой ёмкости и сразу подгружает сохранённые данные.
    Election() {
        candidateCount = 0;
        voterCount = 0;
        candidateCapacity = 2;
        voterCapacity = 2;
        candidates = new Candidate[candidateCapacity];
        voters = new Voter[voterCapacity];
        loadFromFile();
    }

    // Освобождает динамическую память.
    ~Election() {
        delete[] candidates;
        delete[] voters;
    }

    // Линейный поиск кандидата по имени; возвращает индекс или -1.
    int findCandidate(const string& name) const {
        for (int i = 0; i < candidateCount; i++) {
            if (candidates[i].name == name) {
                return i;
            }
        }
        return -1;
    }

    // Линейный поиск избирателя по уникальному номеру; возвращает индекс или -1.
    int findVoter(const string& id) const {
        for (int i = 0; i < voterCount; i++) {
            if (voters[i].id == id) {
                return i;
            }
        }
        return -1;
    }

    // Меню «Добавить кандидата»: запрос имени, проверки, добавление и сохранение.
    void addCandidate() {
        string prompts[] = {
            "Имя кандидата"
        };
        string values[1];
        if (!readForm(prompts, values, 1,
            "Введите имя нового кандидата.")) {
            return; // пользователь отменил форму
        }
        if (!validName(values[0])) {
            std::cout << "Некорректное имя!\n";
            waitForMenu();
            return;
        }
        if (findCandidate(values[0]) != -1) {
            std::cout << "Такой кандидат уже существует!\n";
            waitForMenu();
            return;
        }
        appendCandidate(values[0]);
        if (saveToFile()) {
            std::cout << "Кандидат успешно добавлен!\n";
        }
        waitForMenu();
    }

    // Меню «Удалить кандидата»: поиск, проверка на голоса, подтверждение и сдвиг массива.
    void deleteCandidate() {
        string prompts[] = {
            "Имя кандидата для удаления"
        };
        string values[1];
        if (!readForm(prompts, values, 1,
            "Введите имя кандидата, которого нужно удалить.")) {
            return;
        }
        int index = findCandidate(values[0]);
        if (index == -1) {
            std::cout << "Кандидат не найден!\n";
            waitForMenu();
            return;
        }
        // Нельзя удалять кандидата, за которого уже отданы голоса.
        if (candidates[index].votes > 0) {
            std::cout << "Нельзя удалить кандидата, "
                 << "за которого уже голосовали!\n";
            waitForMenu();
            return;
        }
        std::cout << "\nУдалить кандидата "
             << candidates[index].name << "?\n";
        std::cout << "Enter - подтвердить, Esc - отменить.\n";
        // Подтверждение удаления: Enter — да, Esc — нет, F1 — справка.
        while (true) {
            int key = getKey();
            if (key == ENTER_KEY) {
                break;
            }
            if (key == ESC_KEY) {
                std::cout << "Удаление отменено.\n";
                waitForMenu();
                return;
            }
            if (key == F1_KEY) {
                showHelp("Enter подтверждает удаление, Esc отменяет.");
            }
        }
        // Сдвиг массива влево, чтобы закрыть «дыру» после удаляемого элемента.
        for (int i = index; i < candidateCount - 1; i++) {
            candidates[i] = candidates[i + 1];
        }
        candidateCount--;
        if (saveToFile()) {
            std::cout << "Кандидат удалён.\n";
        }
        waitForMenu();
    }

    // Меню «Найти кандидата»: запрос имени и вывод найденной информации.
    void searchCandidate() const {
        string prompts[] = {
            "Имя кандидата"
        };
        string values[1];
        if (!readForm(prompts, values, 1,
            "Введите имя кандидата для поиска.")) {
            return;
        }
        int index = findCandidate(values[0]);
        if (index == -1) {
            std::cout << "Кандидат не найден!\n";
        }
        else {
           
            std::cout << "\nИмя: " << candidates[index].name << endl;
            std::cout << "\nНомер Кандидата: "<< index + 1 << endl;
            std::cout << "Голосов: " << candidates[index].votes << endl;

        }
        waitForMenu();
    }

    // Меню «Показать кандидатов»: вывод списка с номерами и голосами.
    void showCandidates() const {
        std::cout << "\n========== КАНДИДАТЫ ==========\n";
        if (candidateCount == 0) {
            std::cout << "Список пуст.\n";
        }
        for (int i = 0; i < candidateCount; i++) {
            std::cout << i + 1 << ". "
                 << candidates[i].name
                 << " | Голосов: "
                 << candidates[i].votes << endl;
        }
        waitForMenu();
    }

    // Меню «Зарегистрировать избирателя»: номер + имя, проверки и добавление.
    void registerVoter() {
        string prompts[] = {
            "Уникальный номер избирателя",
            "Имя избирателя"
        };
        string values[2];
        if (!readForm(prompts, values, 2,
            "Введите уникальный номер и имя избирателя. "
            "Tab переключает поля, Shift+Tab возвращает назад.")) {
            return;
        }
        if (!validName(values[0]) || !validName(values[1])) {
            std::cout << "Некорректные данные!\n";
            waitForMenu();
            return;
        }
        if (findVoter(values[0]) != -1) {
            std::cout << "Такой избиратель уже зарегистрирован!\n";
            waitForMenu();
            return;
        }
        Voter voter;
        voter.id = values[0];
        voter.name = values[1];
        voter.hasVoted = false;
        voter.votedFor = "";
        appendVoter(voter);
        if (saveToFile()) {
            std::cout << "Избиратель успешно зарегистрирован!\n";
        }
        waitForMenu();
    }

    // Меню «Показать избирателей»: номер, имя, статус каждого.
    void showVoters() const {
        std::cout << "\n========== ИЗБИРАТЕЛИ ==========\n";
        if (voterCount == 0) {
            std::cout << "Список избирателей пуст.\n";
        }
        for (int i = 0; i < voterCount; i++) {
            std::cout << "\nНомер: " << voters[i].id;
            std::cout << "\nИмя: " << voters[i].name;
            std::cout << "\nСтатус: "
                 << (voters[i].hasVoted
                     ? "Проголосовал"
                     : "Не голосовал");
            std::cout << "\n";
        }
        waitForMenu();
    }

    // Меню «Найти избирателя»: поиск по номеру и вывод данных.
    void searchVoter() const {
        string prompts[] = {
            "Номер избирателя"
        };
        string values[1];
        if (!readForm(prompts, values, 1,
            "Введите уникальный номер избирателя.")) {
            return;
        }
        int index = findVoter(values[0]);
        if (index == -1) {
            std::cout << "Избиратель не найден!\n";
        }
        else {
            std::cout << "\nИмя: " << voters[index].name << endl;
            std::cout << "Номер: " << voters[index].id << endl;
            std::cout << "Статус: "
                 << (voters[index].hasVoted
                     ? "Проголосовал"
                     : "Не голосовал") << endl;
        }
        waitForMenu();
    }

    // Меню «Проголосовать»: проверка избирателя, номера кандидата, подтверждение и запись голоса.
    void vote() {
        if (candidateCount == 0) {
            std::cout << "Нет кандидатов!\n";
            waitForMenu();
            return;
        }
        string prompts[] = {
            "Номер избирателя",
            "Номер кандидата"
        };
        string values[2];
        if (!readForm(prompts, values, 2,
            "Введите номер зарегистрированного избирателя "
            "и номер выбранного кандидата.")) {
            return;
        }
        int voterIndex = findVoter(values[0]);
        if (voterIndex == -1) {
            std::cout << "Избиратель не зарегистрирован!\n";
            waitForMenu();
            return;
        }
        if (voters[voterIndex].hasVoted) {
            std::cout << "Этот избиратель уже голосовал!\n";
            waitForMenu();
            return;
        }
        // Разбор номера кандидата: stringstream + extra отсекает «12abc» и подобное.
        stringstream ss(values[1]);
        int candidateNumber;
        char extra;
        if (!(ss >> candidateNumber) || (ss >> extra) ||
            candidateNumber < 1 ||
            candidateNumber > candidateCount) {
            std::cout << "Неверный номер кандидата!\n";
            waitForMenu();
            return;
        }
        int index = candidateNumber - 1; // перевод в индекс массива
        std::cout << "\nИзбиратель: " << voters[voterIndex].name;
        std::cout << "\nВыбран кандидат: " << candidates[index].name;
        std::cout << "\nEnter - подтвердить, Esc - отменить.\n";
        // Подтверждение голосования: Enter — да, Esc — отмена, F1 — справка.
        while (true) {
            int key = getKey();
            if (key == ENTER_KEY) {
                break;
            }
            if (key == ESC_KEY) {
                std::cout << "Голосование отменено.\n";
                waitForMenu();
                return;
            }
            if (key == F1_KEY) {
                showHelp("Enter подтверждает голосование, Esc отменяет.");
            }
        }
        candidates[index].votes++;
        voters[voterIndex].hasVoted = true;
        voters[voterIndex].votedFor = candidates[index].name;
        if (saveToFile()) {
            std::cout << "Голос успешно учтён!\n";
        }
        else {
            // Откат изменений, чтобы данные в памяти совпадали с файлом при ошибке сохранения.
            candidates[index].votes--;
            voters[voterIndex].hasVoted = false;
            voters[voterIndex].votedFor = "";
            std::cout << "Не удалось сохранить голос. "
                 << "Изменения отменены.\n";
        }
        waitForMenu();
    }

    // Меню «Результаты»: подсчёт процентов, вывод лидеров и определение ничьей.
    void showResults() const {
        std::cout << "\n========== РЕЗУЛЬТАТЫ ==========\n";
        if (candidateCount == 0) {
            std::cout << "Нет кандидатов.\n";
            waitForMenu();
            return;
        }
        int totalVotes = 0;
        int maxVotes = 0;
        for (int i = 0; i < candidateCount; i++) {
            totalVotes += candidates[i].votes;
            if (candidates[i].votes > maxVotes) {
                maxVotes = candidates[i].votes;
            }
        }
        for (int i = 0; i < candidateCount; i++) {
            double percent = 0;
            if (totalVotes > 0) {
                percent = candidates[i].votes * 100.0 / totalVotes;
            }
            std::cout << "\n" << candidates[i].name
                 << " | " << candidates[i].votes
                 << " голосов | " << percent << "%\n";
        }
        std::cout << "\nВсего голосов: " << totalVotes;
        std::cout << "\nЗарегистрировано избирателей: " << voterCount;
        if (totalVotes > 0) {
            std::cout << "\n\nЛидеры:\n";
            for (int i = 0; i < candidateCount; i++) {
                if (candidates[i].votes == maxVotes) {
                    std::cout << "- " << candidates[i].name << endl;
                }
            }
            int winners = 0;
            for (int i = 0; i < candidateCount; i++) {
                if (candidates[i].votes == maxVotes) {
                    winners++;
                }
            }
            if (winners > 1) {
                std::cout << "Результат: ничья!\n";
            }
            else {
                std::cout << "Победитель определён!\n";
            }
        }
        else {
            std::cout << "\nГолосование ещё не проводилось.\n";
        }
        waitForMenu();
    }

    // Сохраняет данные атомарно: пишет во временный файл, затем подменяет основной.
    // При любой ошибке старый файл остаётся целым (или восстанавливается из бэкапа).
    bool saveToFile() const {
        const string tempFile = "election_temp.txt";
        const string backupFile = "election_backup.txt";
        ofstream file(tempFile.c_str());
        if (!file.is_open()) {
            std::cout << "Ошибка создания временного файла!\n";
            return false;
        }
        // Заголовок формата — при загрузке он проверяется, чтобы не читать чужой файл.
        file << "ELECTION_DATA_1\n";
        file << candidateCount << "\n";
        for (int i = 0; i < candidateCount; i++) {
            file << quoted(candidates[i].name) << "\n";
        }
        file << voterCount << "\n";
        // quoted() заключается строку в кавычки и экранирует внутренние кавычки,
        // поэтому имена с пробелами сохраняются и читаются корректно.
        for (int i = 0; i < voterCount; i++) {
            file << quoted(voters[i].id) << " "
                 << quoted(voters[i].name) << " "
                 << voters[i].hasVoted << " "
                 << quoted(voters[i].votedFor) << "\n";
        }
        file.flush();
        if (!file.good()) {
            file.close();
            remove(tempFile.c_str());
            std::cout << "Ошибка записи данных!\n";
            return false;
        }
        file.close();
        if (!file) {
            remove(tempFile.c_str());
            std::cout << "Ошибка закрытия файла!\n";
            return false;
        }
        // Определяем, существует ли уже основной файл — от этого зависит порядок замены.
        ifstream oldFile(FILE_NAME.c_str());
        bool existed = oldFile.good();
        oldFile.close();
        if (remove(backupFile.c_str()) != 0) {
            // Отсутствие старой резервной копии не является ошибкой.
        }
        if (existed) {
            if (rename(FILE_NAME.c_str(),
                       backupFile.c_str()) != 0) {
                remove(tempFile.c_str());
                std::cout << "Не удалось создать резервную копию!\n";
                return false;
            }
        }
        if (rename(tempFile.c_str(), FILE_NAME.c_str()) != 0) {
            // Подмена не удалась — возвращаем бэкап на место.
            if (existed) {
                rename(backupFile.c_str(), FILE_NAME.c_str());
            }
            remove(tempFile.c_str());
            std::cout << "Ошибка сохранения! "
                 << "Предыдущие данные восстановлены.\n";
            return false;
        }
        remove(backupFile.c_str());
        return true;
    }

    // Загружает данные из файла с полной проверкой формата и целостности.
    // При любой ошибке данные не загружаются, счётчики обнуляются.
    void loadFromFile() {
        ifstream file(FILE_NAME.c_str());
        if (!file.is_open()) {
            return; // файла ещё нет — это нормально при первом запуске
        }
        string header;
        int savedCandidates;
        int savedVoters;
        bool valid =
            static_cast<bool>(getline(file, header)) &&
            header == "ELECTION_DATA_1";
        if (!valid ||
            !(file >> savedCandidates) ||
            savedCandidates < 0 ||
            savedCandidates > 10000) {
            std::cout << "Файл данных повреждён. "
                 << "Начато пустое голосование.\n";
            file.close();
            return;
        }
        for (int i = 0; i < savedCandidates; i++) {
            string name;
            if (!(file >> quoted(name)) ||
                !validName(name) ||
                findCandidate(name) != -1) {
                valid = false;
                break;
            }
            appendCandidate(name);
        }
        if (!valid ||
            !(file >> savedVoters) ||
            savedVoters < 0 ||
            savedVoters > 100000) {
            valid = false;
        }
        for (int i = 0; valid && i < savedVoters; i++) {
            Voter voter;
            int status;
            if (!(file >> quoted(voter.id)
                      >> quoted(voter.name)
                      >> status
                      >> quoted(voter.votedFor))) {
                valid = false;
                break;
            }
            if (!validName(voter.id) ||
                !validName(voter.name) ||
                status < 0 || status > 1 ||
                findVoter(voter.id) != -1) {
                valid = false;
                break;
            }
            voter.hasVoted = (status == 1);
            // Согласованность: проголосовавший должен ссылаться на существующего кандидата,
            // а не голосовавший — не должен иметь votedFor.
            if (voter.hasVoted) {
                if (voter.votedFor.empty() ||
                    findCandidate(voter.votedFor) == -1) {
                    valid = false;
                    break;
                }
            }
            else if (!voter.votedFor.empty()) {
                valid = false;
                break;
            }
            appendVoter(voter);
        }
        // После данных не должно остаться «мусора».
        file >> ws;
        if (!file.eof()) {
            valid = false;
        }
        file.close();
        if (!valid) {
            candidateCount = 0;
            voterCount = 0;
            std::cout << "Обнаружена ошибка в файле. "
                 << "Данные не загружены.\n";
            return;
        }
        // Пересчёт голосов по списку избирателей, чтобы votes всегда совпадали с votedFor.
        for (int i = 0; i < candidateCount; i++) {
            candidates[i].votes = 0;
        }
        for (int i = 0; i < voterCount; i++) {
            if (voters[i].hasVoted) {
                int index = findCandidate(voters[i].votedFor);
                if (index != -1) {
                    candidates[index].votes++;
                }
            }
        }
    }
};
 // Рекламная заставка: показывается один раз при запуске.
// 6. ГЛАВНОЕ МЕНЮ
int main() {
     // Рекламная заставка: показывается один раз при запуске.
    clearScreen();
    std::cout << "========================================\n";
    std::cout << "       ЭЛЕКТРОННАЯ СИСТЕМА ВЫБОРОВ\n";
    std::cout << "========================================\n\n";
    std::cout << "  Курсовая работа по дисциплине\n";
    std::cout << "  «Основы программирования»\n\n";
    std::cout << "  Тема: «Электронная система выборов»\n\n";
    std::cout << "  Автор: Губеева Альбина\n";
    std::cout << "  Группа: 861-ТОП243\n\n";
    std::cout << "  Программа позволяет вести список\n";
    std::cout << "  кандидатов и избирателей, проводить\n";
    std::cout << "  голосование и смотреть результаты.\n";
    std::cout << "  Данные сохраняются в текстовый файл.\n\n";
    std::cout << "========================================\n";
    std::cout << "  Нажмите Enter, чтобы продолжить...\n";
    std::cout << "========================================\n";
    getKey();
    // Настраиваем консоль на UTF-8, чтобы русский текст отображался корректно.
    setlocale(LC_ALL, ".UTF8");
    SetConsoleCP(CP_UTF8);
    SetConsoleOutputCP(CP_UTF8);
    Election election; // конструктор сразу загружает данные из файла
    const string menu[] = {
        "Добавить кандидата",
        "Удалить кандидата",
        "Найти кандидата",
        "Показать кандидатов",
        "Зарегистрировать избирателя",
        "Показать избирателей",
        "Найти избирателя",
        "Проголосовать",
        "Результаты голосования",
        "Выход"
    };
    const int menuSize = 10;
    int selected = 0;   // индекс подсвеченного пункта
    bool running = true;
    while (running) {
        clearScreen();
        std::cout << "========================================\n";
        std::cout << "       ЭЛЕКТРОННАЯ СИСТЕМА ВЫБОРОВ\n";
        std::cout << "========================================\n\n";
        std::cout << "Выберите действие:\n\n";
        // Выводим пункты: активный помечен стрелкой.
        for (int i = 0; i < menuSize; i++) {
            if (i == selected) {
                std::cout << " » ";
            }
            else {
                std::cout << "    ";
            }
            std::cout << i + 1 << ". " << menu[i] << "\n";
        }
        std::cout << "\n========================================\n";
        std::cout << "Стрелки - выбор | Enter - подтверждение\n";
        std::cout << "F1 - помощь | Esc - выход\n";
        int key = getKey();
        if (key == UP_KEY) {
            selected--;
            if (selected < 0) {
                selected = menuSize - 1; // переход с первого пункта на последний
            }
        }
        else if (key == DOWN_KEY) {
            selected++;
            if (selected >= menuSize) {
                selected = 0; // переход с последнего пункта на первый
            }
        }
        else if (key == F1_KEY) {
            clearScreen();
            showHelp(
                "Перемещайтесь по меню стрелками.\n"
                "Enter открывает выбранный раздел.\n"
                "Esc предлагает завершить программу.\n"
                "В формах Tab и Shift+Tab переключают поля."
            );
            waitForMenu();
        }
        else if (key == ESC_KEY) {
            std::cout << "\nВыйти из программы?\n";
            std::cout << "Enter - да, Esc - остаться.\n";
            int confirm = getKey();
            if (confirm == ENTER_KEY) {
                running = false;
            }
        }
        else if (key == ENTER_KEY) {
            clearScreen();
            // Диспетчеризация: выбранный пункт вызывает соответствующий метод Election.
            switch (selected) {
            case 0:
                election.addCandidate();
                break;
            case 1:
                election.deleteCandidate();
                break;
            case 2:
                election.searchCandidate();
                break;
            case 3:
                election.showCandidates();
                break;
            case 4:
                election.registerVoter();
                break;
            case 5:
                election.showVoters();
                break;
            case 6:
                election.searchVoter();
                break;
            case 7:
                election.vote();
                break;
            case 8:
                election.showResults();
                break;
            case 9:
                running = false;
                break;
            }
        }
    }
    clearScreen();
    // Финальное сохранение при выходе.
    if (election.saveToFile()) {
        std::cout << "Данные успешно сохранены!\n";
    }
    else {
        std::cout << "Внимание! Не удалось сохранить данные.\n";
    }
    std::cout << "\nСпасибо за использование программы!\n";
    return 0;
}
