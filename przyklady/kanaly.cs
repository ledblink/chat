using System;
using Display;
using Input;
using Sound;
using UI;

// KANALY 3D: hydraulik z myjka cisnieniowa kontra gluty i muchy.
//
// GORA/DOL chodzenie, LEWO/PRAWO obrot, OK strzal (mozna trzymac).
// GORA + DOL razem: pauza.
// Znajdz zawor, a potem wejdz we wlaz (sciana w poziome paski).

// ---------- MAPY ----------
// # sciana, X wlaz, P start, G glut, M mucha, S mydlo, W woda, Z zawor

const int Size = 16;
const int Levels = 3;

// Tylko jedna mapa naraz jest w pamieci.
string[] LoadMap(int number)
{
    if (number == 0)
    {
        string[] map1 = {
            "################",
            "#P..#......#..S#",
            "#...#.G....#...#",
            "#...#......#.G.#",
            "#.###..##..#...#",
            "#......##......#",
            "#......#####.###",
            "###.#..#...#...#",
            "#...#..#.Z.#.W.#",
            "#.W.#..#...#...#",
            "#...#..##.##.G.#",
            "#.G.#..........#",
            "#...####..#....#",
            "#..........#..G#",
            "#..S..G....#...X",
            "################"
        };
        return map1;
    }
    if (number == 1)
    {
        string[] map2 = {
            "################",
            "#Z.M#....W.#..S#",
            "#...#.####.#...#",
            "#...#.#..#.##.##",
            "##.##.#G.#.....#",
            "#.....#..#.###.#",
            "#.#####.##.#.G.#",
            "#..G.......#...#",
            "####.#####.#####",
            "#..#.#...#.....#",
            "#W...#.M.#.###.#",
            "#..#.#...#.#S#.#",
            "####.##.##.#.#.#",
            "#......G.......#",
            "#P..#....#..M..X",
            "################"
        };
        return map2;
    }
    string[] map3 = {
        "################",
        "X.....#...M....#",
        "#.###.#.#####..#",
        "#.#S#.#.#Z..#.G#",
        "#.#.#...#.G.#..#",
        "#...##.##...#..#",
        "#.G.#...###.#.##",
        "#...#.M...#....#",
        "##.##...#.####.#",
        "#...###.#.#..#.#",
        "#.W..G......G..#",
        "#...###.#.#..#.#",
        "##.##...#.####.#",
        "#...#.#.#..M...#",
        "#P....#...W#..S#",
        "################"
    };
    return map3;
}

byte[] grid = new byte[256];        // 0 wolne, 1 sciana, 2 wlaz

// ---------- OBIEKTY ----------

const int Slime = 1;
const int Fly = 2;
const int Spit = 3;
const int Soap = 4;
const int Water = 5;
const int Valve = 6;

const int MaxThings = 24;
int[] kind = new int[MaxThings];    // 0 = puste miejsce
float[] thingX = new float[MaxThings];
float[] thingY = new float[MaxThings];
float[] moveX = new float[MaxThings];
float[] moveY = new float[MaxThings];
int[] life = new int[MaxThings];
int[] wait = new int[MaxThings];    // ms do nastepnego ataku
int[] hurt = new int[MaxThings];    // ms blysku po trafieniu
bool[] awake = new bool[MaxThings];

// ---------- GRAFIKA ----------

// Obrazki 12x12, kazda liczba to jedna kolumna, po 2 bity na punkt (gora = najmlodsze):
// 0 przezroczysty, 1 bialy (#), 2 czarny kontur (o). Podglad jest w komentarzach.
// Jako liczby zajmuja kilka razy mniej pamieci niz jako napisy.
const int Art = 12;
int[] art = {
    // glut
    //   ............
    //   ....oooo....
    //   ...o####o...
    //   ..o######o..
    //   ..o#oo#ooo..
    //   .o##oo#oo#o.
    //   .o########o.
    //   .o#oooooo#o.
    //   o##o#oo#o##o
    //   o###oooo###o
    //   o##########o
    //   .oooooooooo.
    2752512, 9807872, 9787008, 9868640, 10066520, 10132056,
    10130776, 10066520, 9869920, 9787008, 9807872, 2752512,
    // glut, druga klatka
    //   ............
    //   ............
    //   ............
    //   ...oooooo...
    //   ..o######o..
    //   .o#oo##oo#o.
    //   .o#oo##oo#o.
    //   o##########o
    //   o#oooooooo#o
    //   o##o#oo#o##o
    //   o##########o
    //   oooooooooooo
    11173888, 9791488, 9852416, 10119552, 9857408, 10114432,
    10114432, 9857408, 10119552, 9852416, 9791488, 11173888,
    // mucha
    //   oo........oo
    //   o#o......o#o
    //   o##o....o##o
    //   .o##oooo##o.
    //   ..o######o..
    //   ..ooo##ooo..
    //   ..ooo##ooo..
    //   ..o######o..
    //   ...o#oo#o...
    //   ...o####o...
    //   ..o.oooo.o..
    //   ..o......o..
    42, 150, 10529368, 682336, 2451840, 2512256,
    2512256, 2451840, 682336, 10529368, 150, 42,
    // mucha, druga klatka
    //   ............
    //   ............
    //   ............
    //   ....oooo....
    //   ooo######ooo
    //   o#ooo##ooo#o
    //   o#ooo##ooo#o
    //   .oo######oo.
    //   ...o#oo#o...
    //   ...o####o...
    //   ..o.oooo.o..
    //   .o........o.
    10752, 8427008, 2140672, 682240, 2451840, 2512256,
    2512256, 2451840, 682240, 2140672, 8427008, 10752,
    // kropla sluzu
    //   ....oooo....
    //   ..oo####oo..
    //   .o########o.
    //   .o##oo####o.
    //   o##oo######o
    //   o###########
    //   o##########o
    //   o##########o
    //   .o########o.
    //   .o########o.
    //   ..oo####oo..
    //   ....oooo....
    43520, 677280, 2446680, 2446936, 9787030, 9786774,
    9786710, 9786710, 2446680, 2446680, 677280, 42496,
    // mydlo
    //   ........oo..
    //   .......o##o.
    //   ...oo...oo..
    //   ..o##o......
    //   ...oo.......
    //   .oooooooooo.
    //   o##########o
    //   o#oo#oo#oo#o
    //   o##########o
    //   o#oo#oo#oo#o
    //   o##########o
    //   .oooooooooo.
    2793472, 9787392, 10066048, 10066528, 9788000, 10066048,
    10065920, 9787400, 10065958, 10065958, 9787400, 2793472,
    // butelka wody
    //   ....oooo....
    //   ....o##o....
    //   ....oooo....
    //   ...o####o...
    //   ..o######o..
    //   ..oooooooo..
    //   ..o#o##o#o..
    //   ..o######o..
    //   ..o##oo##o..
    //   ..o##oo##o..
    //   ..o######o..
    //   ...oooooo...
    0, 0, 2796032, 9787776, 9791850, 10115430,
    10115430, 9791850, 9787776, 2796032, 0, 0,
    // zawor
    //   ...oooooo...
    //   ..o######o..
    //   .o##o##o##o.
    //   o##oo##oo##o
    //   o#ooo##ooo#o
    //   o##########o
    //   o##########o
    //   o#ooo##ooo#o
    //   o##oo##oo##o
    //   .o##o##o##o.
    //   ..o######o..
    //   ...oooooo...
    174720, 611680, 2463320, 9868950, 10131110, 9786710,
    9786710, 10131110, 9868950, 2463320, 611680, 174720
};

const int Columns = 64;             // kolumna ma 2 piksele
const int Horizon = 28;
float[] depth = new float[Columns];
int[] shown = new int[MaxThings];
float[] shownDepth = new float[MaxThings];

// ---------- STAN GRY ----------

float x, y, angle, dirX, dirY, planeX, planeY;
int level, health, water, kills;
bool hasValve, playing, won;
int reload, jet, pain, refill, noteTime, clock;
int detail = 1;                     // 1 dokladnie, 2 szybciej
int slowFrames;
string note = "";

void Main()
{
    while (true)
    {
        TitleScreen();
        NewGame();
        PlayGame();
        if (won || health <= 0) EndScreen();
    }
}

// ---------- EKRANY ----------

void TitleScreen()
{
    UI.Unlock();
    Input.Release();                // w menu LEWO konczy program

    while (!Input.OkPressed)
    {
        clock = Environment.TickCount;
        Display.Clear();
        Display.DrawText(10, 2, "KANALY 3D", 2);
        DrawArt(clock / 300 % 2, 6, 22, 24);
        DrawArt(2 + clock / 100 % 2, 98, 20, 24);
        Display.DrawText(37, 24, "OK: Start");
        Display.DrawText(37, 34, "GORA+DOL:");
        Display.DrawText(43, 43, "pauza");
        Display.DrawText(25, 56, "LEWO: Wyjscie");
        Display.Show();
        Thread.Sleep(30);
    }

    Input.Use();
    UI.Lock();                      // w grze LEWO obraca
}

void EndScreen()
{
    Sound.Beep(won ? 1500 : 120, 500);
    Display.Clear();
    if (won) Display.DrawText(22, 8, "CZYSTO!", 2);
    else Display.DrawText(22, 8, "ZALANY!", 2);
    Display.DrawText(25, 34, $"Poziom: {Math.Min(level + 1, Levels)}/{Levels}");
    Display.DrawText(25, 46, $"Potwory: {kills}");
    Display.Show();
    Thread.Sleep(2500);
}

// Zwraca false, gdy gracz konczy gre.
bool PauseScreen()
{
    bool ignored = Input.OkPressed || Input.LeftPressed;    // stare nacisniecia

    while (true)
    {
        Display.Clear();
        Display.DrawText(34, 4, "PAUZA", 2);
        Display.DrawText(16, 28, "OK: Graj dalej");
        Display.DrawText(16, 40, "LEWO: Menu gry");
        Display.DrawText(16, 52, "PRAWO: SHITBOX");
        Display.Show();

        if (Input.OkPressed) return true;
        if (Input.LeftPressed) return false;
        if (Input.RightPressed) UI.Home();
        Thread.Sleep(30);
    }
}

// ---------- PRZEBIEG GRY ----------

void NewGame()
{
    level = 0;
    health = 100;
    water = 30;
    kills = 0;
    won = false;
    playing = true;
    LoadLevel();
}

void PlayGame()
{
    int last = Environment.TickCount;

    while (playing)
    {
        clock = Environment.TickCount;
        int ms = Math.Clamp(clock - last, 1, 150);
        last = clock;
        ChooseDetail(ms);

        if (Input.Up && Input.Down)
        {
            if (!PauseScreen()) return;
            last = Environment.TickCount;
            reload = 300;
            continue;
        }

        MovePlayer(ms / 1000f);
        UseWasher(ms);
        MoveThings(ms);
        if (health <= 0) playing = false;

        Display.Clear();
        DrawWalls();
        DrawThings();
        DrawWasher();
        DrawHud(ms);
        Display.Show();

        int used = Environment.TickCount - clock;
        if (used < 30) Thread.Sleep(30 - used);
    }
}

// Gdy plytka nie nadaza, sciany licza sie co druga kolumne.
void ChooseDetail(int ms)
{
    if (detail == 2) return;
    if (ms > 110) slowFrames++;
    else if (slowFrames > 0) slowFrames--;
    if (slowFrames > 12) detail = 2;
}

void Say(string text)
{
    note = text;
    noteTime = 1800;
}

void LoadLevel()
{
    for (int i = 0; i < MaxThings; i++) kind[i] = 0;
    hasValve = false;
    angle = 0;
    reload = 300;

    string[] map = LoadMap(level);
    for (int row = 0; row < Size; row++)
    {
        string line = map[row];
        for (int column = 0; column < Size; column++)
        {
            char c = line[column];
            grid[row * Size + column] = (byte)(c == '#' ? 1 : c == 'X' ? 2 : 0);

            if (c == 'P')
            {
                x = column + 0.5f;
                y = row + 0.5f;
            }
            else if (c == 'G') AddThing(Slime, column + 0.5f, row + 0.5f);
            else if (c == 'M') AddThing(Fly, column + 0.5f, row + 0.5f);
            else if (c == 'S') AddThing(Soap, column + 0.5f, row + 0.5f);
            else if (c == 'W') AddThing(Water, column + 0.5f, row + 0.5f);
            else if (c == 'Z') AddThing(Valve, column + 0.5f, row + 0.5f);
        }
    }

    Aim();
    Say($"Poziom {level + 1}");
}

int AddThing(int type, float atX, float atY)
{
    for (int i = 0; i < MaxThings; i++)
    {
        if (kind[i] != 0) continue;
        kind[i] = type;
        thingX[i] = atX;
        thingY[i] = atY;
        life[i] = type == Slime ? 3 : 2;
        wait[i] = 600;
        hurt[i] = 0;
        awake[i] = false;
        return i;
    }
    return -1;
}

// ---------- GRACZ ----------

void Aim()
{
    dirX = Math.Cos(angle);
    dirY = Math.Sin(angle);
    planeX = -dirY * 0.66f;
    planeY = dirX * 0.66f;
}

int Cell(float atX, float atY)
{
    return grid[(int)atY * Size + (int)atX];
}

bool Free(float atX, float atY, float radius)
{
    return Cell(atX - radius, atY - radius) == 0 && Cell(atX + radius, atY - radius) == 0
        && Cell(atX - radius, atY + radius) == 0 && Cell(atX + radius, atY + radius) == 0;
}

void MovePlayer(float seconds)
{
    if (Input.Left) angle -= 2.4f * seconds;
    if (Input.Right) angle += 2.4f * seconds;
    Aim();

    float step = 0;
    if (Input.Up) step = 2.6f * seconds;
    if (Input.Down) step = -1.8f * seconds;
    if (step == 0) return;

    float nextX = x + dirX * step;
    float nextY = y + dirY * step;
    if (Free(nextX, y, 0.2f)) x = nextX;
    if (Free(x, nextY, 0.2f)) y = nextY;

    if (Cell(x + dirX * 0.6f, y + dirY * 0.6f) == 2) UseHatch();
}

void UseHatch()
{
    if (!hasValve)
    {
        if (noteTime <= 0) Say("Brak zaworu!");
        return;
    }

    Sound.Beep(1200, 250);
    level++;
    if (level < Levels)
    {
        LoadLevel();
        return;
    }
    won = true;
    playing = false;
}

void UseWasher(int ms)
{
    if (reload > 0) reload -= ms;
    if (jet > 0) jet -= ms;
    if (pain > 0) pain -= ms;

    // Zbiornik sam dolewa troche wody, zeby nie utknac bez amunicji.
    refill += ms;
    if (refill > 1200)
    {
        refill = 0;
        if (water < 6) water++;
    }

    bool fire = Input.OkPressed || Input.Ok;
    if (!fire || reload > 0) return;
    reload = 280;
    if (water == 0)
    {
        Sound.Beep(180, 30);
        return;
    }

    water--;
    jet = 110;
    Sound.Beep(2200, 25);

    // Trafia najblizszego potwora przy celowniku, jesli nie zaslania go sciana.
    int target = -1;
    float nearest = 20;
    for (int i = 0; i < MaxThings; i++)
    {
        if (kind[i] != Slime && kind[i] != Fly) continue;
        float dx = thingX[i] - x;
        float dy = thingY[i] - y;
        float ahead = dx * dirX + dy * dirY;
        float side = dy * dirX - dx * dirY;
        if (ahead < 0.1f || ahead > nearest || Math.Abs(side) > 0.38f) continue;

        int column = Math.Clamp(32 + (int)(side / ahead * 48), 0, Columns - 1);
        if (depth[column] > ahead)
        {
            nearest = ahead;
            target = i;
        }
    }
    if (target >= 0) HitMonster(target);
}

void HitMonster(int i)
{
    awake[i] = true;
    hurt[i] = 160;
    life[i]--;
    if (life[i] > 0) return;

    kills++;
    Sound.Beep(400, 80);
    // Co trzeci potwor zostawia wode.
    kind[i] = kills % 3 == 0 ? Water : 0;
}

void HurtPlayer(int amount)
{
    health -= amount;
    pain = 250;
    Sound.Beep(150, 90);
}

// ---------- POTWORY ----------

bool CanSee(float fromX, float fromY)
{
    float dx = x - fromX;
    float dy = y - fromY;
    int steps = (int)(Math.Max(Math.Abs(dx), Math.Abs(dy)) * 3) + 1;
    dx /= steps;
    dy /= steps;
    for (int i = 1; i < steps; i++)
    {
        fromX += dx;
        fromY += dy;
        if (Cell(fromX, fromY) != 0) return false;
    }
    return true;
}

void MoveThings(int ms)
{
    for (int i = 0; i < MaxThings; i++)
    {
        int type = kind[i];
        if (type == 0) continue;

        float dx = x - thingX[i];
        float dy = y - thingY[i];
        float distance = Math.Sqrt(dx * dx + dy * dy);

        if (type == Spit) MoveSpit(i, ms / 1000f, distance);
        else if (type >= Soap)
        {
            if (distance < 0.6f) PickUp(i);
        }
        else if (distance < 9) MoveMonster(i, ms, dx, dy, distance);
    }
}

void MoveMonster(int i, int ms, float dx, float dy, float distance)
{
    if (hurt[i] > 0) hurt[i] -= ms;
    if (wait[i] > 0) wait[i] -= ms;

    if (!awake[i])
    {
        if (distance < 7 && CanSee(thingX[i], thingY[i])) awake[i] = true;
        return;
    }

    bool fly = kind[i] == Fly;
    float reach = fly ? 3f : 0.7f;

    if (distance > reach)
    {
        float step = (fly ? 1.5f : 1.0f) * ms / 1000f / distance;
        if (Free(thingX[i] + dx * step, thingY[i], 0.2f)) thingX[i] += dx * step;
        if (Free(thingX[i], thingY[i] + dy * step, 0.2f)) thingY[i] += dy * step;
    }

    if (wait[i] > 0) return;

    if (!fly && distance < 0.9f)
    {
        HurtPlayer(7);
        wait[i] = 1200;
    }
    else if (fly && distance < 6)
    {
        wait[i] = 1800;
        if (!CanSee(thingX[i], thingY[i])) return;
        int spit = AddThing(Spit, thingX[i], thingY[i]);
        if (spit < 0) return;
        moveX[spit] = dx / distance * 3;
        moveY[spit] = dy / distance * 3;
    }
}

void MoveSpit(int i, float seconds, float distance)
{
    thingX[i] += moveX[i] * seconds;
    thingY[i] += moveY[i] * seconds;

    if (distance < 0.4f)
    {
        kind[i] = 0;
        HurtPlayer(8);
    }
    else if (Cell(thingX[i], thingY[i]) != 0) kind[i] = 0;
}

void PickUp(int i)
{
    if (kind[i] == Soap)
    {
        if (health >= 100) return;
        health = Math.Min(100, health + 35);
        Say("Mydlo +35");
    }
    else if (kind[i] == Water)
    {
        water = Math.Min(99, water + 15);
        Say("Woda +15");
    }
    else
    {
        hasValve = true;
        Say("Zawor! Do wlazu");
    }
    kind[i] = 0;
    Sound.Beep(1600, 60);
}

// ---------- RYSOWANIE 3D ----------

void DrawWalls()
{
    int lastCell = -1;

    for (int c = 0; c < Columns; c += detail)
    {
        float camera = c / 32f - 1;
        float rayX = dirX + planeX * camera;
        float rayY = dirY + planeY * camera;
        if (Math.Abs(rayX) < 0.0001f) rayX = 0.0001f;
        if (Math.Abs(rayY) < 0.0001f) rayY = 0.0001f;

        // Promien skacze po polach mapy az do sciany.
        int cell = (int)y * Size + (int)x;
        float deltaX = Math.Abs(1 / rayX);
        float deltaY = Math.Abs(1 / rayY);
        int stepX = rayX < 0 ? -1 : 1;
        int stepY = rayY < 0 ? -Size : Size;
        float sideX = (rayX < 0 ? x - (int)x : (int)x + 1 - x) * deltaX;
        float sideY = (rayY < 0 ? y - (int)y : (int)y + 1 - y) * deltaY;
        bool alongX = true;

        while (grid[cell] == 0)
        {
            alongX = sideX < sideY;
            if (alongX)
            {
                sideX += deltaX;
                cell += stepX;
            }
            else
            {
                sideY += deltaY;
                cell += stepY;
            }
        }

        float distance = Math.Max(0.1f, alongX ? sideX - deltaX : sideY - deltaY);
        depth[c] = distance;
        if (detail == 2) depth[c + 1] = distance;

        int half = (int)Math.Min(60f, 26f / distance);
        int top = Horizon - half;
        int bottom = Horizon + half;

        if (grid[cell] == 2) DrawHatch(c * 2, top, half);
        else if (cell == lastCell || distance > 6)
        {
            // Im dalej, tym rzadsze pionowe linie.
            float shade = alongX ? distance : distance + 2;
            DrawColumn(c, top, bottom, shade);
            if (detail == 2) DrawColumn(c + 1, top, bottom, shade);
        }
        lastCell = cell;
    }
}

void DrawColumn(int c, int top, int bottom, float shade)
{
    int left = c * 2;
    if (shade < 1.8f) Display.FillRect(left, top, 2, bottom - top);
    else if (shade < 4) Display.DrawLine(left, top, left, bottom);
    else if (shade < 7 && c % 2 == 0) Display.DrawLine(left, top, left, bottom);
    else
    {
        if (c % 4 == 0) Display.DrawLine(left, top, left, bottom);
        Display.DrawPixel(left, top);
        Display.DrawPixel(left, bottom);
    }
}

void DrawHatch(int left, int top, int half)
{
    for (int i = 0; i < 8; i++)
    {
        Display.FillRect(left, top + i * half / 4, detail * 2, Math.Max(1, half / 8));
    }
}

void DrawThings()
{
    // Od najdalszego do najblizszego.
    int count = 0;
    for (int i = 0; i < MaxThings; i++)
    {
        if (kind[i] == 0) continue;
        float ahead = (thingX[i] - x) * dirX + (thingY[i] - y) * dirY;
        if (ahead < 0.25f || ahead > 11) continue;

        int place = count;
        while (place > 0 && shownDepth[place - 1] < ahead)
        {
            shown[place] = shown[place - 1];
            shownDepth[place] = shownDepth[place - 1];
            place--;
        }
        shown[place] = i;
        shownDepth[place] = ahead;
        count++;
    }

    for (int i = 0; i < count; i++) DrawThing(shown[i], shownDepth[i]);
    Display.SetColor(1);
}

void DrawThing(int i, float ahead)
{
    int type = kind[i];
    float side = (thingY[i] - y) * dirX - (thingX[i] - x) * dirY;
    int middle = 64 + (int)(side / ahead * 97);

    float scale = type == Slime ? 0.7f : type == Fly ? 0.55f : type == Spit ? 0.22f : 0.4f;
    int size = (int)(52 * scale / ahead);
    if (size < 2 || size > 110) return;

    int top = Horizon + (int)(26 / ahead) - size;       // stoi na podlodze
    if (type == Fly) top = Horizon - size / 2 + (int)(Math.Sin(clock / 200f) * 3 / ahead);
    if (type == Spit) top = Horizon - size / 2;

    int picture = type + 1;
    if (type == Slime) picture = clock / 300 % 2;
    if (type == Fly) picture = 2 + clock / 100 % 2;
    if (hurt[i] > 0 && type < Spit && clock / 40 % 2 == 0) return;

    int left = middle - size / 2;
    for (int at = 0; at < size; at += 2)
    {
        int screen = left + at;
        if (screen < 0 || screen > 127) continue;
        if (depth[screen / 2] < ahead) continue;
        DrawStrip(art[picture * Art + at * Art / size], screen, top, size, 2);
    }
}

// Jedna pionowa kolumna obrazka; jednakowe punkty rysuje razem.
void DrawStrip(int bits, int left, int top, int size, int width)
{
    int row = 0;
    while (bits != 0)
    {
        int color = bits & 3;
        int first = row;
        while (bits != 0 && (bits & 3) == color)
        {
            bits >>= 2;
            row++;
        }
        if (color == 0) continue;

        int from = first * size / Art;
        int height = row * size / Art - from;
        if (height <= 0) continue;
        Display.SetColor(color == 1 ? 1 : 0);
        Display.FillRect(left, top + from, width, height);
    }
}

void DrawArt(int picture, int left, int top, int size)
{
    for (int at = 0; at < size; at++) DrawStrip(art[picture * Art + at * Art / size], left + at, top, size, 1);
    Display.SetColor(1);
}

void DrawWasher()
{
    bool walking = Input.Up || Input.Down;
    int sway = walking ? (int)(Math.Sin(clock / 120f) * 3) : 0;
    int left = 60 + sway;
    int top = (jet > 0 ? 45 : 43) + Math.Abs(sway) / 2;

    if (jet > 0)
    {
        Display.DrawLine(63 + sway, top, 63, Horizon);
        Display.DrawLine(65 + sway, top, 64, Horizon);
        Display.DrawCircle(64, Horizon, 2 + clock / 30 % 3);
    }
    else
    {
        Display.SetColor(2);
        Display.DrawPixel(64, Horizon);
        Display.SetColor(1);
    }

    // lufa, korpus i waz
    Display.SetColor(0);
    Display.FillRect(left, top, 9, 14);
    Display.FillRect(left - 4, top + 6, 17, 8);
    Display.SetColor(1);
    Display.DrawRect(left + 2, top, 5, 8);
    Display.DrawRect(left - 3, top + 7, 15, 8);
    Display.FillRect(left + 3, top + 9, 3, 4);
}

void DrawHud(int ms)
{
    if (pain > 0) Display.DrawRect(0, 0, 128, 56);

    Display.SetColor(0);
    Display.FillRect(0, 56, 128, 8);
    Display.SetColor(1);
    Display.DrawText(0, 57, $"HP{Math.Max(0, health)}");
    Display.DrawText(44, 57, $"H2O:{water}");
    if (hasValve) Display.DrawText(92, 57, "ZAWOR");

    if (noteTime > 0)
    {
        noteTime -= ms;
        Display.SetColor(0);
        Display.FillRect(0, 0, 128, 9);
        Display.SetColor(1);
        Display.DrawText((128 - note.Length * 6) / 2, 1, note);
    }
}
