// ============================================================
//  ЭЛЕКТРОННАЯ СИСТЕМА ВЫБОРОВ
//  Курсовая работа по дисциплине «Основы программирования»
//  Автор: Губеева Альбина, группа 861-ТОП243
//  Назначение программы:
//    - ведение списка кандидатов (добавление, удаление, поиск);
//    - ведение списка избирателей (регистрация, поиск, просмотр);
//    - проведение голосования (один избиратель — один голос);
//    - вывод результатов (проценты, лидеры, определение ничьей);
//    - сохранение и загрузка данных в текстовый файл.
// ============================================================
#include <windows.h>   // SetConsoleCP, SetConsoleOutputCP, WideCharToMultiByte
#include <iostream>    // std::cout, std::endl
#include <fstream>     // std::ifstream, std::ofstream
#include <string>      // std::string, std::wstring
#include <sstream>     // std::stringstream
#include <iomanip>     // std::quoted
#include <conio.h>     // _getwch
#include <clocale>     // setlocale
#include <cstdio>      // remove, rename
#include <locale.h>    // LC_ALL

using namespace std;

// ============================================================
//  1. КЛАВИШИ УПРАВЛЕНИЯ
// ============================================================
// Искусственные коды для клавиш, которые не помещаются в один байт
// (стрелки, F1, Shift+Tab). Значения 1001+ выбраны так, чтобы
// не пересекаться с реальными ASCII-кодами (0..255).
enum Key {
    ENTER_KEY = 13,      // Enter (ASCII)
    ESC_KEY = 27,        // Esc (ASCII)
    TAB_KEY = 9,         // Tab (ASCII)
    BACKSPACE_KEY = 8,   // Backspace (ASCII)
    UP_KEY = 1001,       // стрелка вверх
    DOWN_KEY = 1002,     // стрелка вниз
    F1_KEY = 1003,       // F1
    SHIFT_TAB_KEY = 1004,// Shift+Tab
    OTHER_KEY = 1005     // прочие спецклавиши
};

// Читает одно нажатие без ожидания Enter.
// _getwch() читает Unicode-символ без эха (не печатает его на экран).
// Спецклавиши в Windows приходят двумя байтами: сначала 0 или 224
// (признак спецклавиши), затем реальный скан-код. Поэтому при
// первом байте-префиксе читаем второй и переводим его в наш enum.
// Возвращает: код клавиши из enum Key или обычный ASCII-символ.
int getKey() {
    int key = _getwch();          // читаем первый код
    if (key == 0 || key == 224) { // признак спецклавиши
        key = _getwch();          // читаем реальный скан-код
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
// Использует system("cls") — просто и надёжно, но медленно на больших
// объёмах вывода. Для консольной программы приемлемо.
void clearScreen() {
    system("cls");
}
// ============================================================
//  2. СТРУКТУРЫ ДАННЫХ
// ============================================================
// Кандидат: имя и число поданных за него голосов.
// Голоса хранятся здесь, а не пересчитываются каждый раз, чтобы
// быстро получать результаты. При загрузке из файла голоса
// пересчитываются по списку избирателей (см. loadFromFile).
struct Candidate {
    string name;   // ФИО кандидата
    int votes;     // количество голосов
};
// Избиратель: уникальный номер, имя, факт голосования и за кого голосовал.
// votedFor хранит имя кандидата (а не индекс), чтобы при загрузке
// можно было пересчитать голоса и проверить согласованность данных.
struct Voter {
    string id;         // уникальный номер (строка, а не число — гибче)
    string name;       // ФИО избирателя
    bool hasVoted;     // голосовал ли уже
    string votedFor;   // имя кандидата, за которого проголосовал
};

// ============================================================
//  3. СПРАВКА
// ============================================================

// Универсальный экран помощи: заголовок, текст ситуации и список
// горячих клавиш. Вызывается по F1 из любого места программы,
// поэтому текст ситуации передаётся параметром message.
// Параметры:
//   message — текст, зависящий от контекста вызова.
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

// Пауза после действия: пользователь должен увидеть результат
// и сам вернуться в меню.
// Enter и Esc равнозначны (оба возвращают в меню), F1 снова
// показывает справку, остальные клавиши игнорируются — это
// защищает от случайных нажатий.
void waitForMenu() {
    std::cout << "\nНажмите Enter или Esc для возврата в меню.\n";
    while (true) {                       // ждём «правильную» клавишу
        int key = getKey();
        if (key == ENTER_KEY || key == ESC_KEY) {
            return;
        }
        if (key == F1_KEY) {
            showHelp("Enter или Esc возвращают в главное меню.");
        }
    }
}

// ============================================================
//  4. МНОГОПОЛЬНЫЙ ВВОД
// ============================================================

// Перекодирует широкую строку (UTF-16, wchar_t) в UTF-8 для
// хранения в std::string и вывода в консоль.
// Алгоритм в два шага: сначала узнаём нужный размер буфера,
// затем выделяем строку и заполняем её.
// Параметры:
//   text — исходная строка в wstring (Unicode).
// Возвращает: UTF-8 строку.
string wideToUtf8(const wstring& text) {
    if (text.empty()) {
        return "";
    }
    // 1-й вызов: узнаём размер результата (передаём nullptr как буфер)
    int size = WideCharToMultiByte(
        CP_UTF8, 0, text.c_str(), (int)text.size(),
        nullptr, 0, nullptr, nullptr
    );
    string result(size, '\0');
    // 2-й вызов: реально конвертируем в буфер
    WideCharToMultiByte(
        CP_UTF8, 0, text.c_str(), (int)text.size(),
        &result[0], size, nullptr, nullptr
    );
    return result;
}

// Универсальная форма с несколькими полями.
// Ввод идёт в wstring (Unicode), чтобы корректно принимать кириллицу
// (обычный cin с char-буфером ломает кодировку).
// Наружу возвращается уже UTF-8 через values[].
// Параметры:
//   prompts    — массив подсказок для каждого поля (не изменяется);
//   values     — массив для возвращаемых значений (заполняется);
//   fieldCount — количество полей (1..10);
//   help       — текст справки по F1.
// Возвращает:
//   true  — форма заполнена и подтверждена (Enter на последнем поле);
//   false — пользователь отменил ввод (Esc).
bool readForm(const string prompts[],
              string values[],
              int fieldCount,
              const string& help) {
    // Временное хранилище введённых символов в Unicode.
    // Фиксированный размер 10 — компромисс между простотой и
    // гибкостью; больше полей в формах всё равно не используется.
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
                std::cout << "_"; // визуальный курсор
            }
            std::cout << "\n";
        }
        // Подсказка по управлению под формой.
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
        // Контекстная справка: показываем help и ждём любую клавишу,
        // чтобы вернуться к форме.
        if (key == F1_KEY) {
            showHelp(help);
            std::cout << "\nНажмите любую клавишу.";
            getKey(); // пауза до нажатия
        }
        // Переход к следующему полю по кругу.
        // (current + 1) % fieldCount: после последнего поля — первое.
        else if (key == TAB_KEY) {
            current = (current + 1) % fieldCount;
        }
        // Переход к предыдущему полю; +fieldCount защищает от
        // отрицательного индекса (current = -1 превращается в fieldCount-1).
        else if (key == SHIFT_TAB_KEY) {
            current = (current - 1 + fieldCount) % fieldCount;
        }
        // Enter: проверить поле и либо перейти дальше, либо завершить форму.
        else if (key == ENTER_KEY) {
            if (wideValues[current].empty()) {
                // Пустое поле запрещено.
                std::cout << "\nПоле обязательно для заполнения!";
                getKey(); // показать сообщение и подождать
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
        // Суррогатные коды 0xD800..0xDFFF (используются в парах для
        // эмодзи и редких иероглифов) в одиночку невалидны — пропускаем.
        else if (key >= 32 && key <= 0xFFFF &&
                 !(key >= 0xD800 && key <= 0xDFFF)) {
            wideValues[current] += static_cast<wchar_t>(key);
        }
    }
}

// ============================================================
//  5. КЛАСС СИСТЕМЫ ГОЛОСОВАНИЯ
// ============================================================
// Инкапсулирует всё состояние выборов: массивы кандидатов и
// избирателей, их размеры и работу с файлом.
// Память выделяется вручную через new[]/delete[] (по условию
// курсовой — без std::vector).
// Инварианты:
//   - candidateCount <= candidateCapacity;
//   - voterCount <= voterCapacity;
//   - у каждого проголосовавшего votedFor указывает на
//     существующего кандидата;
//   - candidates[i].votes == числу избирателей с votedFor == candidates[i].name.
class Election {
private:
    Candidate* candidates;     // массив кандидатов
    Voter* voters;             // массив избирателей
    int candidateCount;        // сколько реально занято
    int voterCount;            // сколько реально занято
    int candidateCapacity;     // сколько элементов реально выделено
    int voterCapacity;
    const string FILE_NAME = "election_data.txt";

    // Удваивает вместимость массива кандидатов и копирует старые данные.
    // Амортизированно O(1) на добавление элемента.
    // Использует схему «выделить новый → скопировать → освободить старый».
    void resizeCandidates() {
        candidateCapacity *= 2;
        Candidate* temp =
            new Candidate[candidateCapacity];
        for (int i = 0; i < candidateCount; i++) {
            temp[i] = candidates[i]; // копируем старые
        }
        delete[] candidates;         // освобождаем старый массив
        candidates = temp;           // переключаемся на новый
    }

    // Удваивает вместимость массива избирателей и копирует старые данные.
    // Полный аналог resizeCandidates, но для массива Voter.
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
    // Голоса нового кандидата инициализируются нулём.
    void appendCandidate(const string& name) {
        if (candidateCount == candidateCapacity) {
            resizeCandidates(); // место кончилось — расширяем
        }
        candidates[candidateCount].name = name;
        candidates[candidateCount].votes = 0;
        candidateCount++;
    }

    // Добавляет избирателя в конец массива, при необходимости расширяя его.
    // Копирует структуру voter целиком (все поля).
    void appendVoter(const Voter& voter) {
        if (voterCount == voterCapacity) {
            resizeVoters();
        }
        voters[voterCount] = voter;
        voterCount++;
    }

    // Проверяет, что имя непустое и не содержит символов,
    // ломающих формат файла (точка с запятой, переводы строк).
    // Возвращает true, если имя допустимо.
    bool validName(const string& name) const {
        return !name.empty() &&
            name.find(';') == string::npos &&
            name.find('\n') == string::npos &&
            name.find('\r') == string::npos;
    }

public:
    // Конструктор: создаёт пустые массивы небольшой ёмкости
    // и сразу подгружает сохранённые данные из файла.
    // Начальная ёмкость 2 — минимально разумная; при росте
    // удваивается в resize-методах.
    Election() {
        candidateCount = 0;
        voterCount = 0;
        candidateCapacity = 2;
        voterCapacity = 2;
        candidates = new Candidate[candidateCapacity];
        voters = new Voter[voterCapacity];
        loadFromFile(); // подгружаем при старте
    }

    // Деструктор: освобождает динамическую память.
    // Парное освобождение к new[] в конструкторе и resize-методах.
    ~Election() {
        delete[] candidates;
        delete[] voters;
    }

    // Линейный поиск кандидата по имени.
    // Возвращает индекс в массиве candidates или -1, если не найден.
    // O(n) — для небольших списков приемлемо.
    int findCandidate(const string& name) const {
        for (int i = 0; i < candidateCount; i++) {
            if (candidates[i].name == name) {
                return i;
            }
        }
        return -1; // не нашли
    }

    // Линейный поиск избирателя по уникальному номеру.
    // Возвращает индекс в массиве voters или -1, если не найден.
    int findVoter(const string& id) const {
        for (int i = 0; i < voterCount; i++) {
            if (voters[i].id == id) {
                return i;
            }
        }
        return -1;
    }

    // Меню «Добавить кандидата»:
    //   1) запросить имя через форму;
    //   2) проверить корректность имени;
    //   3) проверить, что такого кандидата ещё нет;
    //   4) добавить и сохранить в файл.
    // Отмена формы (Esc) — тихий выход без сообщений.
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

    // Меню «Удалить кандидата»:
    //   1) запросить имя;
    //   2) найти кандидата;
    //   3) запретить удаление, если за него уже голосовали;
    //   4) подтвердить удаление (Enter/Esc);
    //   5) сдвинуть массив влево, уменьшить счётчик;
    //   6) сохранить в файл.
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
        // Нельзя удалять кандидата, за которого уже отданы голоса:
        // иначе нарушится инвариант «votes == число votedFor».
        if (candidates[index].votes > 0) {
            std::cout << "Нельзя удалить кандидата, "
                 << "за которого уже голосовали!\n";
            waitForMenu();
            return;
        }
        // Подтверждение удаления: Enter — да, Esc — нет, F1 — справка.
        std::cout << "\nУдалить кандидата "
             << candidates[index].name << "?\n";
        std::cout << "Enter - подтвердить, Esc - отменить.\n";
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
        // Элементы после index сдвигаются на одну позицию.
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
    // Если не найден — короткое сообщение.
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
            // Номер кандидата = индекс + 1 (пользователь видит
            // нумерацию с единицы, как в меню и результатах).
            std::cout << "\nИмя: " << candidates[index].name << endl;
            std::cout << "\nНомер Кандидата: "<< index + 1 << endl;
            std::cout << "Голосов: " << candidates[index].votes << endl;
        }
        waitForMenu();
    }

    // Меню «Показать кандидатов»: список с номерами и голосами.
    // Активная строка не подсвечивается — это не выбор, а просмотр.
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

    // Меню «Зарегистрировать избирателя»:
    //   1) запросить номер и имя через двухпольную форму;
    //   2) проверить оба поля на корректность;
    //   3) проверить, что номер ещё не занят;
    //   4) добавить избирателя (hasVoted=false, votedFor="");
    //   5) сохранить.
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
        if (findVoter(values[0]) != -1) { // номер уже занят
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
    // Статус выводится как «Проголосовал» / «Не голосовал».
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

    // Меню «Проголосовать»:
    //   1) убедиться, что есть кандидаты;
    //   2) запросить номер избирателя и номер кандидата;
    //   3) проверить: избиратель зарегистрирован, ещё не голосовал;
    //   4) проверить корректность номера кандидата (число в диапазоне);
    //   5) подтвердить (Enter/Esc);
    //   6) применить изменения: votes++, hasVoted=true, votedFor=имя;
    //   7) сохранить; при ошибке сохранения — откатить изменения.
    // Откат важен, чтобы данные в памяти совпадали с файлом.
    void vote() {
        if (candidateCount == 0) { // голосовать не за кого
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
        if (voters[voterIndex].hasVoted) { // повторное голосование запрещено
            std::cout << "Этот избиратель уже голосовал!\n";
            waitForMenu();
            return;
        }
        // Разбор номера кандидата: stringstream + extra отсекает «12abc»
        // и подобное. Если после числа остались символы — ошибка.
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
        // Подтверждение голосования: Enter — да, Esc — отмена, F1 — справка.
        std::cout << "\nИзбиратель: " << voters[voterIndex].name;
        std::cout << "\nВыбран кандидат: " << candidates[index].name;
        std::cout << "\nEnter - подтвердить, Esc - отменить.\n";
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
        // Применяем изменения.
        candidates[index].votes++;
        voters[voterIndex].hasVoted = true;
        voters[voterIndex].votedFor = candidates[index].name;
        if (saveToFile()) {
            std::cout << "Голос успешно учтён!\n";
        }
        else {
            // Откат изменений, чтобы данные в памяти совпадали с файлом
            // при ошибке сохранения (транзакционность).
            candidates[index].votes--;
            voters[voterIndex].hasVoted = false;
            voters[voterIndex].votedFor = "";
            std::cout << "Не удалось сохранить голос. "
                 << "Изменения отменены.\n";
        }
        waitForMenu();
    }

    // Меню «Результаты»:
    //   1) 1-й проход — суммарные голоса и максимум;
    //   2) 2-й проход — вывод с процентами;
    //   3) вывод лидеров и определение ничьей.
    // Проценты считаются от общего числа поданных голосов
    // (totalVotes), а не от числа избирателей.
    void showResults() const {
        std::cout << "\n========== РЕЗУЛЬТАТЫ ==========\n";
        if (candidateCount == 0) {
            std::cout << "Нет кандидатов.\n";
            waitForMenu();
            return;
        }
        // 1-й проход: суммарные голоса и максимум.
        int totalVotes = 0;
        int maxVotes = 0;
        for (int i = 0; i < candidateCount; i++) {
            totalVotes += candidates[i].votes;
            if (candidates[i].votes > maxVotes) {
                maxVotes = candidates[i].votes;
            }
        }
        // 2-й проход: вывод с процентами.
        for (int i = 0; i < candidateCount; i++) {
            double percent = 0;
            if (totalVotes > 0) { // защита от деления на 0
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
            // Выводим всех, у кого максимум голосов.
            for (int i = 0; i < candidateCount; i++) {
                if (candidates[i].votes == maxVotes) {
                    std::cout << "- " << candidates[i].name << endl;
                }
            }
            // Считаем, сколько лидеров — определяем ничью.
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

    // Сохраняет данные атомарно.
    // Схема:
    //   1) пишем данные во временный файл tempFile;
    //   2) если основной файл существует, переименовываем его в backupFile;
    //   3) переименовываем tempFile в основной FILE_NAME;
    //   4) удаляем backupFile.
    // При любой ошибке старый файл остаётся целым (или восстанавливается
    // из бэкапа). Это защищает от потери данных при сбое на середине записи.
    // Возвращает true при успехе, false — при ошибке.
    bool saveToFile() const {
        const string tempFile = "election_temp.txt";
        const string backupFile = "election_backup.txt";
        ofstream file(tempFile.c_str());
        if (!file.is_open()) {
            std::cout << "Ошибка создания временного файла!\n";
            return false;
        }
        // Заголовок формата — при загрузке он проверяется,
        // чтобы не читать «чужой» файл (или от другой версии программы).
        file << "ELECTION_DATA_1\n";
        // Кандидаты: количество, затем по одному имени на строку.
        file << candidateCount << "\n";
        for (int i = 0; i < candidateCount; i++) {
            file << quoted(candidates[i].name) << "\n";
        }
        // Избиратели: количество, затем по одной строке на избирателя.
        // quoted() заключается строку в кавычки и экранирует внутренние
        // кавычки, поэтому имена с пробелами сохраняются и читаются корректно.
        file << voterCount << "\n";
        for (int i = 0; i < voterCount; i++) {
            file << quoted(voters[i].id) << " "
                 << quoted(voters[i].name) << " "
                 << voters[i].hasVoted << " "
                 << quoted(voters[i].votedFor) << "\n";
        }
        // Сбрасываем буфер в файл и проверяем, что запись прошла успешно.
        file.flush();
        if (!file.good()) {
            file.close();
            remove(tempFile.c_str());
            std::cout << "Ошибка записи данных!\n";
            return false;
        }
        file.close();
        if (!file) { // проверяем, что закрытие прошло успешно
            remove(tempFile.c_str());
            std::cout << "Ошибка закрытия файла!\n";
            return false;
        }
        // Определяем, существует ли уже основной файл — от этого
        // зависит порядок замены.
        ifstream oldFile(FILE_NAME.c_str());
        bool existed = oldFile.good();
        oldFile.close();
        // Убираем старый бэкап, если он есть (не ошибка, если нет).
        if (remove(backupFile.c_str()) != 0) {
            // Отсутствие старой резервной копии не является ошибкой.
        }
        // Шаг 1: основной файл -> бэкап (если основной существует).
        if (existed) {
            if (rename(FILE_NAME.c_str(),
                       backupFile.c_str()) != 0) {
                remove(tempFile.c_str());
                std::cout << "Не удалось создать резервную копию!\n";
                return false;
            }
        }
        // Шаг 2: temp -> основной.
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
        // Всё прошло успешно — чистим бэкап.
        remove(backupFile.c_str());
        return true;
    }

    // Загружает данные из файла с полной проверкой формата и целостности.
    // Порядок проверок:
    //   1) заголовок формата;
    //   2) количество кандидатов (0..10000) и сами кандидаты
    //      (корректность имени, отсутствие дубликатов);
    //   3) количество избирателей (0..100000) и сами избиратели
    //      (корректность полей, отсутствие дубликатов номеров,
    //       согласованность hasVoted и votedFor);
    //   4) отсутствие «мусора» после данных.
    // При любой ошибке данные не загружаются, счётчики обнуляются —
    // программа стартует с пустым голосованием, но не падает.
    void loadFromFile() {
        ifstream file(FILE_NAME.c_str());
        if (!file.is_open()) {
            return; // файла ещё нет — это нормально при первом запуске
        }
        string header;
        int savedCandidates;
        int savedVoters;
        // Проверяем заголовок формата.
        bool valid =
            static_cast<bool>(getline(file, header)) &&
            header == "ELECTION_DATA_1";
        // Проверяем количество кандидатов и разумный предел.
        if (!valid ||
            !(file >> savedCandidates) ||
            savedCandidates < 0 ||
            savedCandidates > 10000) {
            std::cout << "Файл данных повреждён. "
                 << "Начато пустое голосование.\n";
            file.close();
            return;
        }
        // Читаем кандидатов.
        for (int i = 0; i < savedCandidates; i++) {
            string name;
            if (!(file >> quoted(name)) ||
                !validName(name) ||
                findCandidate(name) != -1) { // дубликат
                valid = false;
                break;
            }
            appendCandidate(name);
        }
        // Проверяем количество избирателей и разумный предел.
        if (!valid ||
            !(file >> savedVoters) ||
            savedVoters < 0 ||
            savedVoters > 100000) {
            valid = false;
        }
        // Читаем избирателей.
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
                findVoter(voter.id) != -1) { // дубликат номера
                valid = false;
                break;
            }
            voter.hasVoted = (status == 1);
            // Согласованность: проголосовавший должен ссылаться на
            // существующего кандидата, а не голосовавший — не должен
            // иметь votedFor.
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
        // Пропускаем пробелы/переводы строк и проверяем, что достигнут EOF.
        file >> ws;
        if (!file.eof()) {
            valid = false; // что-то лишнее в файле
        }
        file.close();
        if (!valid) {
            candidateCount = 0; // сбрасываем всё
            voterCount = 0;
            std::cout << "Обнаружена ошибка в файле. "
                 << "Данные не загружены.\n";
            return;
        }
        // Пересчёт голосов по списку избирателей, чтобы votes всегда
        // совпадали с votedFor (защита от ручной правки файла).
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

// ============================================================
//  6. ГЛАВНОЕ МЕНЮ
// ============================================================
// Точка входа. Последовательность:
//   1) заставка (показывается один раз);
//   2) настройка консоли на UTF-8;
//   3) создание Election (конструктор сам загружает данные);
//   4) главный цикл с меню (стрелки — выбор, Enter — открыть,
//      F1 — справка, Esc — выход с подтверждением);
//   5) финальное сохранение при выходе.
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
    getKey(); // ждём нажатия любой клавиши

    // Настраиваем консоль на UTF-8, чтобы русский текст
    // отображался корректно (иначе — «кракозябры»).
    setlocale(LC_ALL, ".UTF8");
    SetConsoleCP(CP_UTF8);
    SetConsoleOutputCP(CP_UTF8);

    Election election; // конструктор сразу загружает данные из файла

    // Пункты главного меню. Порядок соответствует switch в цикле ниже.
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

        // Навигация по меню: циклическая (с первого на последний и обратно).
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
            // Контекстная справка по главному меню.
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
            // Выход с подтверждением: Enter — да, любая другая — остаться.
            std::cout << "\nВыйти из программы?\n";
            std::cout << "Enter - да, Esc - остаться.\n";
            int confirm = getKey();
            if (confirm == ENTER_KEY) {
                running = false;
            }
        }
        else if (key == ENTER_KEY) {
            // Диспетчеризация: выбранный пункт вызывает
            // соответствующий метод Election.
            clearScreen();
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
    // Финальное сохранение при выходе (страховка на случай,
    // если пользователь вышел через Esc, а не через пункт «Выход»).
    clearScreen();
    if (election.saveToFile()) {
        std::cout << "Данные успешно сохранены!\n";
    }
    else {
        std::cout << "Внимание! Не удалось сохранить данные.\n";
    }
    std::cout << "\nСпасибо за использование программы!\n";
    return 0;
}
