using System;
using Display;
using Images;
using Input;
using Sound;
using UI;

// SHITBOX CITY: male otwarte miasto widziane z gory.
//
// Pieszo: strzalki chodzenie, OK przy aucie wsiada, OK gdzie indziej strzela.
// W aucie: GORA gaz, DOL hamulec, LEWO/PRAWO skret, OK wysiada.
// Przytrzymaj OK: pauza (powrot do gry, menu gry, menu SHITBOX).
// Kreska przy postaci pokazuje kierunek celu misji.

// ---------- STALE ----------

const int Block = 48;           // rozmiar kwartalu z ulica
const int Road = 16;            // szerokosc ulicy
const int Blocks = 8;
const int World = 400;          // Blocks * Block + Road
const int CarCount = 7;
const int PoliceCount = 3;
const int PedCount = 9;

Image manA = { ".#.", "###", ".#.", "#.#" };
Image manB = { ".#.", "###", ".#.", ".#." };
Image pedImage = { ".#.", ".#.", "###", ".#." };
Image tree = { ".###.", "#.#.#", "##.##", ".###.", "..#.." };

// ---------- STAN GRY ----------

float playerX, playerY, angle, speed;
int faceX = 1, faceY = 0;
bool inCar;
int health, money, stars, starTimer, hurtTimer, frame;

float parkedX, parkedY, parkedAngle;
bool hasParked;

// Auta 0..CarCount-1 to ruch uliczny, dalsze to policja.
int[] carX = new int[CarCount + PoliceCount];
int[] carY = new int[CarCount + PoliceCount];
int[] carDir = new int[CarCount + PoliceCount];     // 0 prawo, 1 dol, 2 lewo, 3 gora
int[] stepX = { 1, 0, -1, 0 };
int[] stepY = { 0, 1, 0, -1 };

int[] pedBlock = new int[PedCount];
int[] pedStep = new int[PedCount];

float bulletX, bulletY;
int bulletDX, bulletDY, bulletLife;

// Misja: 0 szukaj zlecenia, 1 jedz po cel, 2 dowiez, 3 zgub policje
int missionStage, missionType, missionsDone, targetX, targetY, deadline;

string note = "";
int noteTimer;
int cameraX, cameraY;
int okSince;
bool okUsed;
bool playing;

void Main()
{
    while (true)
    {
        TitleMenu();
        NewGame();
        PlayGame();
    }
}

// ---------- MENU ----------

void TitleMenu()
{
    UI.Unlock();
    Input.Release();        // w menu LEWO konczy program

    while (!Input.OkPressed)
    {
        Display.Clear();
        UI.TopBar("SHITBOX CITY");
        DrawCar(24, 28, 0.4f, true);
        DrawCar(104, 28, 2.7f, false);
        Images.Draw(62, 24, manA);
        Display.DrawText(34, 40, "OK: Start");
        Display.DrawText(25, 53, "LEWO: Wyjscie");
        Display.Show();
        Thread.Sleep(40);
    }

    Input.Use();
    UI.Lock();              // w grze LEWO skreca, nie moze zamknac programu
}

bool PauseMenu()
{
    int choice = 0;

    while (true)
    {
        Display.Clear();
        UI.TopBar("Pauza");
        Display.DrawText(10, 18, (choice == 0 ? "> " : "  ") + "Graj dalej");
        Display.DrawText(10, 30, (choice == 1 ? "> " : "  ") + "Menu gry");
        Display.DrawText(10, 42, (choice == 2 ? "> " : "  ") + "Menu SHITBOX");
        Display.DrawText(10, 55, $"Misje:{missionsDone} ${money}");
        Display.Show();

        if (Input.UpPressed && choice > 0) choice--;
        if (Input.DownPressed && choice < 2) choice++;

        if (Input.OkPressed)
        {
            if (choice == 2) UI.Home();
            IgnoreHeldOk();
            return choice == 0;
        }
        Thread.Sleep(30);
    }
}

void IgnoreHeldOk()
{
    okSince = Environment.TickCount;
    okUsed = true;
}

// 0 nic, 1 krotkie OK, 2 przytrzymane OK
int ReadOk()
{
    bool tapped = Input.OkPressed;      // lapie tez wcisniecia krotsze niz klatka

    if (Input.Ok)
    {
        if (okSince == 0)
        {
            okSince = Environment.TickCount;
            okUsed = false;
        }
        else if (!okUsed && Environment.TickCount - okSince > 700)
        {
            okUsed = true;
            return 2;
        }
        return 0;
    }

    if (okSince == 0) return tapped ? 1 : 0;
    okSince = 0;
    return okUsed ? 0 : 1;
}

// ---------- PRZEBIEG GRY ----------

void NewGame()
{
    money = 0;
    missionsDone = 0;
    hasParked = false;
    playing = true;

    Respawn();
    for (int i = 0; i < CarCount + PoliceCount; i++) PlaceCar(i);
    for (int i = 0; i < PedCount; i++) PlacePed(i);
    NextMission();
    IgnoreHeldOk();
    Say("Idz do kolka");
}

void PlayGame()
{
    while (playing)
    {
        int started = Environment.TickCount;
        frame++;

        int ok = ReadOk();
        if (ok == 2 && !PauseMenu()) return;

        if (inCar) Drive(ok == 1);
        else Walk(ok == 1);

        MoveCars();
        MovePeds();
        MoveBullet();
        UpdateStars();
        UpdateMission();
        if (health <= 0) Lose("SZPITAL", 100);

        DrawCity();
        Display.Show();

        int used = Environment.TickCount - started;
        if (used < 33) Thread.Sleep(33 - used);
    }
}

void Say(string text)
{
    note = text;
    noteTimer = 70;
}

void Respawn()
{
    playerX = 3 * Block + 8;
    playerY = 3 * Block + 8;
    inCar = false;
    speed = 0;
    health = 100;
    stars = 0;
    starTimer = 0;
    hurtTimer = 0;
    bulletLife = 0;
}

void Lose(string reason, int cost)
{
    Sound.Beep(150, 600);
    money = Math.Max(0, money - cost);
    Display.Clear();
    Display.DrawText((128 - reason.Length * 12) / 2, 16, reason, 2);
    Display.DrawText(37, 42, $"Kasa ${money}");
    Display.Show();
    Thread.Sleep(1800);

    Respawn();
    for (int i = CarCount; i < CarCount + PoliceCount; i++) PlaceCar(i);
    if (missionStage != 0) NextMission();
    IgnoreHeldOk();
}

// ---------- MIASTO ----------

// Rodzaj kwartalu: 0 park, 1..3 rozne budynki
int BlockKind(int column, int row)
{
    return (column * 7 + row * 5 + column * row) % 4;
}

bool Solid(float x, float y)
{
    if (x < 2 || y < 2 || x > World - 3 || y > World - 3) return true;

    int column = (int)x / Block;
    int row = (int)y / Block;
    int localX = (int)x % Block;
    int localY = (int)y % Block;

    if (localX < 20 || localX >= 44 || localY < 20 || localY >= 44) return false;
    return BlockKind(column, row) != 0;
}

bool Near(float x1, float y1, float x2, float y2, float range)
{
    return Math.Abs(x1 - x2) < range && Math.Abs(y1 - y2) < range;
}

// ---------- GRACZ ----------

void Walk(bool action)
{
    float moveX = 0;
    float moveY = 0;
    if (Input.Left) moveX = -1.6f;
    if (Input.Right) moveX = 1.6f;
    if (Input.Up) moveY = -1.6f;
    if (Input.Down) moveY = 1.6f;

    if (moveX != 0 || moveY != 0)
    {
        faceX = moveX > 0 ? 1 : moveX < 0 ? -1 : 0;
        faceY = moveY > 0 ? 1 : moveY < 0 ? -1 : 0;
        if (!Solid(playerX + moveX, playerY)) playerX += moveX;
        if (!Solid(playerX, playerY + moveY)) playerY += moveY;
    }

    if (action && !EnterCar()) Shoot();
}

bool EnterCar()
{
    if (hasParked && Near(playerX, playerY, parkedX, parkedY, 12))
    {
        playerX = parkedX;
        playerY = parkedY;
        angle = parkedAngle;
        hasParked = false;
        inCar = true;
        speed = 0;
        return true;
    }

    for (int i = 0; i < CarCount + PoliceCount; i++)
    {
        if (i >= CarCount && !PoliceActive(i)) continue;
        if (!Near(playerX, playerY, LaneX(i), LaneY(i), 12)) continue;

        playerX = LaneX(i);
        playerY = LaneY(i);
        angle = carDir[i] * Math.PI / 2;
        inCar = true;
        speed = 0;
        PlaceCar(i);
        Sound.Beep(500, 60);

        if (i >= CarCount) AddStars(2);
        else if (Random.Next(3) == 0) AddStars(1);
        else Say("Fura twoja!");
        return true;
    }
    return false;
}

void Drive(bool leave)
{
    if (Input.Up) speed += 0.14f;
    else if (Input.Down) speed -= 0.2f;
    else speed *= 0.96f;
    speed = Math.Clamp(speed, -1.2f, 3.4f);

    // Stojace auto nie skreca, a na wstecznym skreca odwrotnie.
    float turn = Math.Clamp(speed * 0.06f, -0.1f, 0.1f);
    if (Input.Left) angle -= turn;
    if (Input.Right) angle += turn;

    float side = speed < 0 ? -5 : 5;
    float nextX = playerX + Math.Cos(angle) * speed;
    float nextY = playerY + Math.Sin(angle) * speed;

    if (Solid(nextX + Math.Cos(angle) * side, nextY + Math.Sin(angle) * side))
    {
        if (Math.Abs(speed) > 1.5f) Hurt((int)(Math.Abs(speed) * 3));
        speed = -speed * 0.4f;
    }
    else
    {
        playerX = nextX;
        playerY = nextY;
    }

    for (int i = 0; i < PedCount; i++)
    {
        if (Math.Abs(speed) > 0.8f && Near(playerX, playerY, PedX(i), PedY(i), 6))
        {
            PlacePed(i);
            AddStars(1);
        }
    }

    if (leave && Math.Abs(speed) < 1)
    {
        parkedX = playerX;
        parkedY = playerY;
        parkedAngle = angle;
        hasParked = true;
        inCar = false;
        speed = 0;
    }
    else if (leave) Say("Najpierw zwolnij");
}

void Hurt(int amount)
{
    if (hurtTimer > 0) return;
    health -= amount;
    hurtTimer = 12;
    Sound.Beep(300, 40);
}

void Shoot()
{
    if (bulletLife > 0) return;
    bulletX = playerX;
    bulletY = playerY;
    bulletDX = faceX * 5;
    bulletDY = faceY * 5;
    bulletLife = 12;
    Sound.Beep(2500, 15);
}

void MoveBullet()
{
    if (bulletLife <= 0) return;
    bulletLife--;
    bulletX += bulletDX;
    bulletY += bulletDY;

    if (Solid(bulletX, bulletY))
    {
        bulletLife = 0;
        return;
    }

    for (int i = 0; i < PedCount; i++)
    {
        if (Near(bulletX, bulletY, PedX(i), PedY(i), 4))
        {
            PlacePed(i);
            bulletLife = 0;
            money += 10;
            AddStars(1);
            return;
        }
    }

    for (int i = CarCount; i < CarCount + PoliceCount; i++)
    {
        if (PoliceActive(i) && Near(bulletX, bulletY, LaneX(i), LaneY(i), 6))
        {
            PlaceCar(i);
            bulletLife = 0;
            money += 25;
            AddStars(1);
            return;
        }
    }
}

// ---------- POLICJA ----------

bool PoliceActive(int i)
{
    return i - CarCount < (stars + 1) / 2;
}

void AddStars(int count)
{
    stars = Math.Min(5, stars + count);
    starTimer = 0;
    Say("Policja cie szuka!");
}

void UpdateStars()
{
    if (hurtTimer > 0) hurtTimer--;
    if (stars == 0) return;

    starTimer++;
    for (int i = CarCount; i < CarCount + PoliceCount; i++)
    {
        if (!PoliceActive(i)) continue;
        if (Near(playerX, playerY, LaneX(i), LaneY(i), 60)) starTimer = Math.Min(starTimer, 60);

        if (Near(playerX, playerY, LaneX(i), LaneY(i), 8))
        {
            if (inCar) Hurt(8);
            else
            {
                Lose("ARESZT", money / 2);
                return;
            }
        }
    }

    if (starTimer > 200)
    {
        stars--;
        starTimer = 0;
        if (stars == 0) Say("Zgubiles ich");
    }
}

// ---------- RUCH ULICZNY ----------

// Auta jada srodkiem ulicy, a rysuja sie na prawym pasie.
int LaneX(int i)
{
    return carX[i] - stepY[carDir[i]] * 4;
}

int LaneY(int i)
{
    return carY[i] + stepX[carDir[i]] * 4;
}

void PlaceCar(int i)
{
    do
    {
        carX[i] = Random.Next(Blocks + 1) * Block + 8;
        carY[i] = Random.Next(Blocks + 1) * Block + 8;
    } while (Near(playerX, playerY, carX[i], carY[i], 80));
    carDir[i] = Random.Next(4);
}

bool CanGo(int i, int direction)
{
    int x = carX[i] + stepX[direction] * Block;
    int y = carY[i] + stepY[direction] * Block;
    return x > 0 && y > 0 && x < World && y < World;
}

void ChooseDirection(int i)
{
    int best = -1;

    if (i >= CarCount)
    {
        // Policja wybiera ulice, ktora najbardziej zbliza ja do gracza.
        float shortest = 100000;
        for (int d = 0; d < 4; d++)
        {
            if (!CanGo(i, d)) continue;
            float distance = Math.Abs(carX[i] + stepX[d] * Block - playerX)
                           + Math.Abs(carY[i] + stepY[d] * Block - playerY);
            if (distance < shortest)
            {
                shortest = distance;
                best = d;
            }
        }
        carDir[i] = best;
        return;
    }

    // Zwykle auto nie zawraca na skrzyzowaniu.
    int back = (carDir[i] + 2) % 4;
    do best = Random.Next(4); while (best == back || !CanGo(i, best));
    carDir[i] = best;
}

void MoveCars()
{
    for (int i = 0; i < CarCount + PoliceCount; i++)
    {
        bool police = i >= CarCount;
        if (police && !PoliceActive(i)) continue;

        int steps = police && stars >= 3 && frame % 2 == 0 ? 2 : 1;
        for (int n = 0; n < steps; n++)
        {
            if ((carX[i] - 8) % Block == 0 && (carY[i] - 8) % Block == 0) ChooseDirection(i);
            int size = police ? 2 : 1;
            carX[i] += stepX[carDir[i]] * size;
            carY[i] += stepY[carDir[i]] * size;
        }

        if (!police && Near(playerX, playerY, LaneX(i), LaneY(i), 6))
        {
            if (inCar)
            {
                Hurt(5);
                speed *= 0.5f;
            }
            else Hurt(10);
        }
    }
}

// ---------- PRZECHODNIE ----------

// Przechodzien krazy po chodniku wokol kwartalu: 4 boki po 28 pikseli.
int PedX(int i)
{
    int t = pedStep[i];
    int start = pedBlock[i] % Blocks * Block;
    if (t < 28) return start + 18 + t;
    if (t < 56) return start + 46;
    if (t < 84) return start + 102 - t;
    return start + 18;
}

int PedY(int i)
{
    int t = pedStep[i];
    int start = pedBlock[i] / Blocks * Block;
    if (t < 28) return start + 18;
    if (t < 56) return start + t - 10;
    if (t < 84) return start + 46;
    return start + 130 - t;
}

void PlacePed(int i)
{
    do
    {
        pedBlock[i] = Random.Next(Blocks * Blocks);
        pedStep[i] = Random.Next(112);
    } while (Near(playerX, playerY, PedX(i), PedY(i), 40));
}

void MovePeds()
{
    for (int i = 0; i < PedCount; i++)
    {
        if ((frame + i) % 2 == 0) pedStep[i] = (pedStep[i] + 1) % 112;
    }
}

// ---------- MISJE ----------

void PickTarget()
{
    do
    {
        targetX = Random.Next(Blocks + 1) * Block + 8;
        targetY = Random.Next(Blocks + 1) * Block + 8;
    } while (Near(playerX, playerY, targetX, targetY, 70));
}

void NextMission()
{
    missionStage = 0;
    missionType = missionsDone % 3;
    PickTarget();
}

void StartTimer(int seconds)
{
    deadline = Environment.TickCount + seconds * 1000;
}

int SecondsLeft()
{
    return (deadline - Environment.TickCount) / 1000;
}

void UpdateMission()
{
    if (missionStage == 3)
    {
        if (stars == 0) CompleteMission();
        return;
    }

    if ((missionStage == 1 || missionStage == 2) && SecondsLeft() <= 0)
    {
        Say("Za pozno!");
        Sound.Beep(200, 300);
        NextMission();
        return;
    }

    if (!Near(playerX, playerY, targetX, targetY, 10)) return;

    if (missionStage == 0)
    {
        Sound.Beep(1000, 100);
        if (missionType == 2)
        {
            stars = 3;
            starTimer = 0;
            missionStage = 3;
            Say("Zgub policje!");
            return;
        }
        missionStage = 1;
        PickTarget();
        StartTimer(75);
        Say(missionType == 0 ? "Odbierz paczke" : "Autem po klienta");
    }
    else if (missionType == 1 && !inCar)
    {
        if (noteTimer == 0) Say("Potrzebne auto");
    }
    else if (missionStage == 1)
    {
        Sound.Beep(1300, 100);
        missionStage = 2;
        PickTarget();
        StartTimer(75);
        Say(missionType == 0 ? "Dowiez paczke" : "Zawiez klienta");
    }
    else CompleteMission();
}

void CompleteMission()
{
    missionsDone++;
    int reward = 100 + missionsDone * 50;
    money += reward;
    health = Math.Min(100, health + 40);
    Sound.Beep(1800, 250);
    NextMission();
    Say($"Misja OK! +${reward}");
}

// ---------- RYSOWANIE ----------

void DrawCity()
{
    cameraX = Math.Clamp((int)playerX - 64, 0, World - 128);
    cameraY = Math.Clamp((int)playerY - 36, -8, World - 64);

    Display.Clear();

    int lastColumn = Math.Min(Blocks, (cameraX + 127) / Block);
    int lastRow = Math.Min(Blocks, (cameraY + 63) / Block);
    for (int row = Math.Max(0, cameraY) / Block; row <= lastRow; row++)
    {
        for (int column = cameraX / Block; column <= lastColumn; column++) DrawBlock(column, row);
    }

    for (int i = 0; i < PedCount; i++)
    {
        int x = PedX(i) - cameraX;
        int y = PedY(i) - cameraY;
        if (Visible(x, y)) Images.Draw(x - 1, y - 2, pedImage);
    }

    for (int i = 0; i < CarCount + PoliceCount; i++)
    {
        if (i < CarCount || PoliceActive(i)) DrawTraffic(i);
    }

    if (hasParked) DrawCar((int)parkedX - cameraX, (int)parkedY - cameraY, parkedAngle, false);
    if (bulletLife > 0) Display.FillRect((int)bulletX - cameraX, (int)bulletY - cameraY, 2, 2);

    DrawPlayer();
    DrawTarget();
    DrawHud();
}

bool Visible(int x, int y)
{
    return x > -8 && x < 136 && y > 0 && y < 72;
}

void DrawBlock(int column, int row)
{
    int x = column * Block - cameraX;
    int y = row * Block - cameraY;

    // przerywane linie na srodku ulic
    Display.DrawLine(x + 22, y + 8, x + 27, y + 8);
    Display.DrawLine(x + 36, y + 8, x + 41, y + 8);
    Display.DrawLine(x + 8, y + 22, x + 8, y + 27);
    Display.DrawLine(x + 8, y + 36, x + 8, y + 41);
    if (column >= Blocks || row >= Blocks) return;

    int kind = BlockKind(column, row);
    if (kind == 0)
    {
        Images.Draw(x + 21, y + 22, tree);
        Images.Draw(x + 36, y + 25, tree);
        Images.Draw(x + 27, y + 36, tree);
        return;
    }

    Display.DrawRect(x + 20, y + 20, 24, 24);
    if (kind == 1) Display.DrawRect(x + 24, y + 24, 16, 16);
    else if (kind == 2)
    {
        Display.DrawLine(x + 20, y + 20, x + 43, y + 43);
        Display.DrawLine(x + 43, y + 20, x + 20, y + 43);
    }
    else
    {
        for (int i = 25; i < 42; i += 5) Display.DrawLine(x + i, y + 23, x + i, y + 40);
    }
}

void DrawTraffic(int i)
{
    int x = LaneX(i) - cameraX;
    int y = LaneY(i) - cameraY;
    if (!Visible(x, y)) return;

    bool flat = carDir[i] % 2 == 0;
    int width = flat ? 10 : 6;
    int height = flat ? 6 : 10;
    x -= width / 2;
    y -= height / 2;

    // Policja miga, reszta aut to pelne albo puste prostokaty.
    bool solid = i >= CarCount ? frame / 4 % 2 == 0 : i % 2 == 0;
    if (solid) Display.FillRect(x, y, width, height);
    else Display.DrawRect(x, y, width, height);

    if (i >= CarCount)
    {
        Display.SetColor(2);
        Display.FillRect(x + width / 2 - 1, y + height / 2 - 1, 2, 2);
        Display.SetColor(1);
    }
}

void DrawCar(int x, int y, float heading, bool striped)
{
    float c = Math.Cos(heading);
    float s = Math.Sin(heading);
    int frontX = (int)(c * 5);
    int frontY = (int)(s * 5);
    int sideX = (int)Math.Round(-s * 3);
    int sideY = (int)Math.Round(c * 3);

    Display.DrawLine(x + frontX + sideX, y + frontY + sideY, x + frontX - sideX, y + frontY - sideY);
    Display.DrawLine(x - frontX + sideX, y - frontY + sideY, x - frontX - sideX, y - frontY - sideY);
    Display.DrawLine(x + frontX + sideX, y + frontY + sideY, x - frontX + sideX, y - frontY + sideY);
    Display.DrawLine(x + frontX - sideX, y + frontY - sideY, x - frontX - sideX, y - frontY - sideY);
    if (striped) Display.DrawLine(x + frontX, y + frontY, x - frontX, y - frontY);
}

void DrawPlayer()
{
    int x = (int)playerX - cameraX;
    int y = (int)playerY - cameraY;

    if (inCar) DrawCar(x, y, angle, true);
    else Images.Draw(x - 1, y - 2, frame / 4 % 2 == 0 ? manA : manB);
}

void DrawTarget()
{
    if (missionStage == 3) return;

    int x = targetX - cameraX;
    int y = targetY - cameraY;
    if (Visible(x, y)) Display.DrawCircle(x, y, 5 + frame / 4 % 3);

    float dx = targetX - playerX;
    float dy = targetY - playerY;
    float distance = Math.Sqrt(dx * dx + dy * dy);
    if (distance < 25) return;

    int centerX = (int)playerX - cameraX;
    int centerY = (int)playerY - cameraY;
    dx /= distance;
    dy /= distance;
    Display.DrawLine(centerX + (int)(dx * 11), centerY + (int)(dy * 11),
                     centerX + (int)(dx * 16), centerY + (int)(dy * 16));
}

void DrawHud()
{
    Display.SetColor(0);
    Display.FillRect(0, 0, 128, 9);
    Display.SetColor(1);
    Display.DrawText(0, 0, $"${money}");
    if (missionStage == 1 || missionStage == 2) Display.DrawText(42, 0, $"{SecondsLeft()}s");
    for (int i = 0; i < stars; i++) Display.DrawText(66 + i * 6, 0, "*");
    Display.DrawText(104, 0, $"+{Math.Max(0, health)}");

    if (noteTimer > 0)
    {
        noteTimer--;
        Display.SetColor(0);
        Display.FillRect(0, 55, 128, 9);
        Display.SetColor(1);
        Display.DrawText((128 - note.Length * 6) / 2, 56, note);
    }
}
