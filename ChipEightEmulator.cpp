#include <iostream>
#include <cstdint>
#include <fstream>
#include <string>
#include <cstring>
#include <chrono>
#include <thread>
#include <cctype>
#include <conio.h>

constexpr uint16_t PROGRAM_START_ADDRESS = 0x200;
constexpr int DISPLAY_SIZE = 64 * 32;
constexpr uint8_t FONTSET_START_ADDRESS = 0x50;
constexpr int CYCLES_PER_FRAME = 10;
constexpr int KEY_HOLD_FRAMES = 4;

using namespace std;

class Chip8
{

public:
    uint8_t memory[4096];
    uint8_t V[16];
    uint16_t I = 0;
    uint16_t pc = PROGRAM_START_ADDRESS;
    uint16_t stack[16];
    uint8_t sp = 0;
    uint8_t delay_timer = 0;
    uint8_t sound_timer = 0;
    uint8_t display[DISPLAY_SIZE];
    uint8_t keypad[16];

    void init()
    {
        memset(memory, 0, sizeof(memory));
        memset(V, 0, sizeof(V));
        memset(stack, 0, sizeof(stack));
        memset(display, 0, sizeof(display));
        memset(keypad, 0, sizeof(keypad));
        I = 0;
        sp = 0;
        pc = PROGRAM_START_ADDRESS;
        delay_timer = 0;
        sound_timer = 0;
        copyFontSet();
    }

    bool loadROM(const string& filepath)
    {
        ifstream file(filepath, ios::binary | ios::ate);
        if (!file.is_open())
        {
            cerr << "Failed to Open File" << endl;
            return false;
        }

        streamsize rawSize = file.tellg();
        if (rawSize <= 0)
        {
            cerr << "File is empty" << endl;
            return false;
        }

        size_t size = static_cast<size_t>(rawSize);
        if (size > 4096 - PROGRAM_START_ADDRESS)
        {
            cerr << "File size too large" << endl;
            return false;
        }

        file.seekg(0, ios::beg);
        file.read(reinterpret_cast<char*>(&memory[PROGRAM_START_ADDRESS]), rawSize);
        return static_cast<bool>(file);
    }

    void cycle()
    {
        if (pc + 1 >= 4096) return;

        uint16_t opcode = (static_cast<uint16_t>(memory[pc]) << 8) | memory[pc + 1];
        uint16_t category = opcode & 0xF000;
        uint8_t X = (opcode & 0x0F00) >> 8;
        uint8_t Y = (opcode & 0x00F0) >> 4;
        uint8_t N = opcode & 0x000F;
        uint8_t NN = opcode & 0x00FF;
        uint16_t NNN = opcode & 0x0FFF;

        pc += 2;

        switch (category)
        {
        case 0x0000:
        {
            if (opcode == 0x00E0)
            {
                memset(display, 0, sizeof(display));
            }
            else if (opcode == 0x00EE && sp > 0)
            {
                sp--;
                pc = stack[sp];
            }
            break;
        }

        case 0x1000:
        {
            pc = NNN;
            break;
        }

        case 0x2000:
        {
            if (sp < 16)
            {
                stack[sp] = pc;
                sp++;
                pc = NNN;
            }
            break;
        }

        case 0x3000:
        {
            if (V[X] == NN) pc += 2;
            break;
        }

        case 0x4000:
        {
            if (V[X] != NN) pc += 2;
            break;
        }

        case 0x5000:
        {
            if ((opcode & 0x000F) == 0 && V[X] == V[Y]) pc += 2;
            break;
        }

        case 0x6000:
        {
            V[X] = NN;
            break;
        }

        case 0x7000:
        {
            V[X] += NN;
            break;
        }

        case 0x8000:
        {
            if (N == 0x00) V[X] = V[Y];
            else if (N == 0x01) V[X] |= V[Y];
            else if (N == 0x02) V[X] &= V[Y];
            else if (N == 0x03) V[X] ^= V[Y];
            else if (N == 0x04)
            {
                uint16_t sum = static_cast<uint16_t>(V[X]) + V[Y];
                V[X] = static_cast<uint8_t>(sum & 0xFF);
                V[0xF] = (sum > 0xFF) ? 1 : 0;
            }
            else if (N == 0x05)
            {
                uint8_t borrowFlag = (V[X] >= V[Y]) ? 1 : 0;
                V[X] = static_cast<uint8_t>(V[X] - V[Y]);
                V[0xF] = borrowFlag;
            }
            else if (N == 0x06)
            {
                uint8_t lsb = V[X] & 0x01;
                V[X] >>= 1;
                V[0xF] = lsb;
            }
            else if (N == 0x07)
            {
                uint8_t borrowFlag = (V[Y] >= V[X]) ? 1 : 0;
                V[X] = static_cast<uint8_t>(V[Y] - V[X]);
                V[0xF] = borrowFlag;
            }
            else if (N == 0x0E)
            {
                uint8_t msb = (V[X] & 0x80) >> 7;
                V[X] = static_cast<uint8_t>(V[X] << 1);
                V[0xF] = msb;
            }
            break;
        }

        case 0x9000:
        {
            if ((opcode & 0x000F) == 0 && V[X] != V[Y]) pc += 2;
            break;
        }

        case 0xA000:
        {
            I = NNN;
            break;
        }

        case 0xD000:
        {
            uint8_t startX = V[X] % 64;
            uint8_t startY = V[Y] % 32;

            V[0xF] = 0;

            for (int row = 0; row < N; row++)
            {
                if (static_cast<size_t>(I) + row >= 4096) break;
                uint8_t spriteByte = memory[I + row];

                for (int col = 0; col < 8; col++)
                {
                    if (!(spriteByte & (0x80 >> col))) continue;

                    uint8_t x = (startX + col) % 64;
                    uint8_t y = (startY + row) % 32;

                    size_t idx = static_cast<size_t>(y) * 64 + x;
                    if (display[idx] == 1) V[0xF] = 1;
                    display[idx] ^= 1;
                }
            }
            break;
        }

        case 0xE000:
        {
            if (NN == 0x9E)
            {
                if (keypad[V[X] & 0x0F] != 0) pc += 2;
            }
            else if (NN == 0xA1)
            {
                if (keypad[V[X] & 0x0F] == 0) pc += 2;
            }
            break;
        }

        case 0xF000:
        {
            if (NN == 0x1E)
            {
                I = static_cast<uint16_t>(I + V[X]);
            }
            else if (NN == 0x29)
            {
                I = static_cast<uint16_t>(FONTSET_START_ADDRESS + ((V[X] & 0x0F) * 5));
            }
            else if (NN == 0x33)
            {
                if (static_cast<size_t>(I) + 2 < 4096)
                {
                    uint8_t val = V[X];
                    memory[I] = val / 100;
                    memory[I + 1] = (val / 10) % 10;
                    memory[I + 2] = val % 10;
                }
            }
            else if (NN == 0x0A)
            {
                bool keyPressed = false;
                for (uint8_t k = 0; k < 16; ++k)
                {
                    if (keypad[k] != 0)
                    {
                        V[X] = k;
                        keyPressed = true;
                        break;
                    }
                }
                if (!keyPressed)
                {
                    pc -= 2;
                }
            }
            else if (NN == 0x55)
            {
                int maxIdx = X & 0x0F;
                for (int i = 0; i <= maxIdx && static_cast<size_t>(I) + i < 4096; i++)
                {
                    memory[I + i] = V[i];
                }
            }
            else if (NN == 0x65)
            {
                int maxIdx = X & 0x0F;
                for (int i = 0; i <= maxIdx && static_cast<size_t>(I) + i < 4096; ++i)
                {
                    V[i] = memory[I + i];
                }
            }
            else if (NN == 0x07)
            {
                V[X] = delay_timer;
            }
            else if (NN == 0x15)
            {
                delay_timer = V[X];
            }
            else if (NN == 0x18)
            {
                sound_timer = V[X];
            }
            break;
        }

        default:
            break;
        }
    }

    void tickTimers()
    {
        if (delay_timer > 0) --delay_timer;
        if (sound_timer > 0) --sound_timer;
    }

    void renderASCII()
    {
        for (int i = 0; i < 66; i++) cout << '_';
        cout << '\n' << '|';

        for (int i = 0; i < DISPLAY_SIZE; i++)
        {
            if (display[i] == 0) cout << ' ';
            else cout << "\033[44;97m \033[0m";

            if ((i + 1) % 64 == 0)
            {
                cout << "|\n";
                if (i + 1 < DISPLAY_SIZE) cout << '|';
            }
        }

        for (int i = 0; i < 64; i++) cout << '_';
        cout << "|\n";
    }

private:
    void copyFontSet()
    {
        constexpr uint8_t FONTSET[80] =
        {
            0xF0, 0x90, 0x90, 0x90, 0xF0, // 0
            0x20, 0x60, 0x20, 0x20, 0x70, // 1
            0xF0, 0x10, 0xF0, 0x80, 0xF0, // 2
            0xF0, 0x10, 0xF0, 0x10, 0xF0, // 3
            0x90, 0x90, 0xF0, 0x10, 0x10, // 4
            0xF0, 0x80, 0xF0, 0x10, 0xF0, // 5
            0xF0, 0x80, 0xF0, 0x90, 0xF0, // 6
            0xF0, 0x10, 0x20, 0x40, 0x40, // 7
            0xF0, 0x90, 0xF0, 0x90, 0xF0, // 8
            0xF0, 0x90, 0xF0, 0x10, 0xF0, // 9
            0xF0, 0x90, 0xF0, 0x90, 0x90, // A
            0xE0, 0x90, 0xE0, 0x90, 0xE0, // B
            0xF0, 0x80, 0x80, 0x80, 0xF0, // C
            0xE0, 0x90, 0x90, 0x90, 0xE0, // D
            0xF0, 0x80, 0xF0, 0x80, 0xF0, // E
            0xF0, 0x80, 0xF0, 0x80, 0x80  // F
        };

        for (int i = 0; i < 80; i++)
        {
            memory[FONTSET_START_ADDRESS + i] = FONTSET[i];
        }
    }
};

void resetCursor()
{
    cout << "\033[H";
}

int mapCharToChip8Key(char ch)
{
    switch (static_cast<char>(tolower(static_cast<unsigned char>(ch))))
    {
    case '1': return 0x1;
    case '2': return 0x2;
    case '3': return 0x3;
    case '4': return 0xC;
    case 'q': return 0x4;
    case 'w': return 0x5;
    case 'e': return 0x6;
    case 'r': return 0xD;
    case 'a': return 0x7;
    case 's': return 0x8;
    case 'd': return 0x9;
    case 'f': return 0xE;
    case 'z': return 0xA;
    case 'x': return 0x0;
    case 'c': return 0xB;
    case 'v': return 0xF;
    default:  return -1;
    }
}

void pollConsoleKeypad(Chip8& chip, int keyHoldCounters[16], bool& quitRequested)
{
    for (int k = 0; k < 16; ++k)
    {
        if (keyHoldCounters[k] > 0)
        {
            --keyHoldCounters[k];
            if (keyHoldCounters[k] == 0)
            {
                chip.keypad[k] = 0;
            }
        }
    }

    while (_kbhit())
    {
        int raw = _getch();
        if (raw == 27) // ESC to quit cleanly
        {
            quitRequested = true;
            return;
        }
        if (raw == 0 || raw == 224)
        {
            // Extended keys (arrows/function keys) send a prefix byte then a scan code
            if (_kbhit()) (void)_getch();
            continue;
        }

        int mapped = mapCharToChip8Key(static_cast<char>(raw));
        if (mapped >= 0 && mapped < 16)
        {
            chip.keypad[mapped] = 1;
            keyHoldCounters[mapped] = KEY_HOLD_FRAMES;
        }
    }
}

int main()
{
    Chip8 chip;
    chip.init();

    string filename;
    cout << "Enter ROM filename: ";
    cin >> filename;

    if (!chip.loadROM(filename))
    {
        return 1;
    }

    // Clear screen once before entering the 60 Hz frame loop
    cout << "\033[2J\033[H";

    int keyHoldCounters[16] = {0};
    bool quitRequested = false;
    constexpr auto frameDuration = chrono::microseconds(16667); // ~60 Hz

    while (!quitRequested)
    {
        auto frameStart = chrono::steady_clock::now();

        pollConsoleKeypad(chip, keyHoldCounters, quitRequested);
        if (quitRequested) break;

        for (int i = 0; i < CYCLES_PER_FRAME; ++i)
        {
            chip.cycle();
        }

        chip.tickTimers();

        resetCursor();
        chip.renderASCII();
        cout << "Keys: 1-4/Q-R/A-F/Z-V | ESC: Quit | DT: "
             << static_cast<int>(chip.delay_timer)
             << " ST: " << static_cast<int>(chip.sound_timer) << "   \n";

        auto elapsed = chrono::steady_clock::now() - frameStart;
        if (elapsed < frameDuration)
        {
            this_thread::sleep_for(frameDuration - elapsed);
        }
    }

    cout << "\033[0m\nExiting emulator.\n";
    return 0;
}
