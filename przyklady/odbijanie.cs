using System;
using Display;
using Input;
using Sound;

// Gra: odbijaj pilke paletka. Gora/dol steruje, OK zaczyna od nowa.
// Wyjscie: przytrzymaj LEWO.
const int PaddleHeight = 16;

float x, y, dx, dy;
int paddle = 24;
int score = 0;
bool playing = true;

void Restart()
{
    x = 64;
    y = Random.Next(10, 54);
    dx = 2.0f;
    dy = 1.3f;
    score = 0;
    playing = true;
}

void Move()
{
    if (Input.Up) paddle -= 3;
    if (Input.Down) paddle += 3;
    paddle = Math.Clamp(paddle, 0, Display.Height - PaddleHeight);

    x += dx;
    y += dy;
    if (y < 2 || y > 61) dy = -dy;
    if (x > 125) dx = -Math.Abs(dx);

    if (x < 6 && dx < 0)
    {
        if (y >= paddle - 2 && y <= paddle + PaddleHeight + 2)
        {
            dx = -dx * 1.05f;
            score++;
            Sound.Beep(1200, 30);
        }
        else
        {
            playing = false;
            Sound.Beep(200, 400);
        }
    }
}

void Draw()
{
    Display.Clear();
    Display.FillRect(1, paddle, 3, PaddleHeight);
    Display.FillCircle((int)x, (int)y, 2);
    Display.DrawText(60, 0, score);
    if (!playing) Display.DrawText(20, 28, $"Koniec! Wynik {score}");
    Display.Show();
}

Restart();

while (true)
{
    if (playing) Move();
    else if (Input.OkPressed) Restart();

    Draw();
    Thread.Sleep(15);
}
