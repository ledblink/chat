using System;
using Display;
using Input;
using Sound;

// PONG: Ty (lewa paletka) kontra komputer.
// Menu: GORA/DOL poziom, OK start, LEWO wyjscie z programu.
// Gra:  GORA/DOL ruch, OK pauza, LEWO powrot do menu.

const int PaddleWidth = 3;
const int PaddleHeight = 14;
const int BallSize = 3;
const int WinScore = 5;

float playerY, computerY;
float ballX, ballY, speedX, speedY;
int playerScore, computerScore;
int level = 1;

void Main()
{
    while (true)
    {
        ShowMenu();
        PlayGame();
    }
}

// ---------- MENU ----------

void ShowMenu()
{
    Input.Release();    // w menu LEWO wychodzi z programu

    while (!Input.OkPressed)
    {
        if (Input.UpPressed && level < 3) level++;
        if (Input.DownPressed && level > 1) level--;

        Display.Clear();
        Display.DrawText(40, 4, "PONG", 2);
        Display.DrawText(22, 28, "Poziom: " + LevelName());
        Display.DrawText(34, 42, "OK: Start");
        Display.DrawText(25, 54, "LEWO: Wyjscie");
        Display.Show();
        Thread.Sleep(20);
    }

    Input.Use();        // w grze LEWO nalezy do nas
}

string LevelName()
{
    if (level == 1) return "Latwy";
    if (level == 2) return "Sredni";
    return "Trudny";
}

// ---------- GRA ----------

void PlayGame()
{
    playerScore = 0;
    computerScore = 0;
    playerY = (Display.Height - PaddleHeight) / 2;
    computerY = playerY;
    ResetBall(1);

    while (playerScore < WinScore && computerScore < WinScore)
    {
        if (Input.LeftPressed) return;
        if (Input.OkPressed && !Pause()) return;

        MovePlayer();
        MoveComputer();
        MoveBall();
        CheckScore();
        DrawGame();
        Display.Show();
        Thread.Sleep(10);
    }

    ShowResult();
}

void ResetBall(int direction)
{
    ballX = (Display.Width - BallSize) / 2;
    ballY = Random.Next(10, Display.Height - 10);
    speedX = direction * (1.6f + level * 0.3f);
    speedY = Random.Next(-12, 13) / 10.0f;
}

float LimitPaddle(float y)
{
    return Math.Clamp(y, 0, Display.Height - PaddleHeight);
}

void MovePlayer()
{
    if (Input.Up) playerY -= 2.5f;
    if (Input.Down) playerY += 2.5f;
    playerY = LimitPaddle(playerY);
}

void MoveComputer()
{
    // Komputer reaguje dopiero, gdy pilka leci w jego strone.
    if (speedX < 0) return;

    float maxStep = 0.6f + level * 0.28f;
    float distance = ballY + BallSize / 2 - (computerY + PaddleHeight / 2);
    computerY = LimitPaddle(computerY + Math.Clamp(distance, -maxStep, maxStep));
}

void MoveBall()
{
    ballX += speedX;
    ballY += speedY;

    if (ballY < 0)
    {
        ballY = 0;
        speedY = -speedY;
    }
    else if (ballY > Display.Height - BallSize)
    {
        ballY = Display.Height - BallSize;
        speedY = -speedY;
    }

    int rightEdge = Display.Width - PaddleWidth - BallSize;

    if (speedX < 0 && ballX <= PaddleWidth && ballX > -BallSize && HitsPaddle(playerY))
    {
        ballX = PaddleWidth;
        Bounce(playerY);
    }
    else if (speedX > 0 && ballX >= rightEdge && ballX < Display.Width && HitsPaddle(computerY))
    {
        ballX = rightEdge;
        Bounce(computerY);
    }
}

bool HitsPaddle(float paddleY)
{
    return ballY + BallSize >= paddleY && ballY <= paddleY + PaddleHeight;
}

void Bounce(float paddleY)
{
    // Im dalej od srodka paletki, tym ostrzejszy kat. Kazde odbicie przyspiesza.
    float offset = ballY + BallSize / 2 - (paddleY + PaddleHeight / 2);
    speedY = offset * 0.25f;
    speedX = Math.Clamp(-speedX * 1.06f, -4.5f, 4.5f);
    Sound.Beep(900, 25);
}

void CheckScore()
{
    if (ballX < -BallSize)
    {
        computerScore++;
        Sound.Beep(250, 200);
        ResetBall(1);
    }
    else if (ballX > Display.Width)
    {
        playerScore++;
        Sound.Beep(1500, 200);
        ResetBall(-1);
    }
}

// ---------- RYSOWANIE ----------

void DrawGame()
{
    Display.Clear();

    for (int y = 0; y < Display.Height; y += 8) Display.FillRect(63, y, 1, 4);

    Display.DrawText(40, 2, playerScore, 2);
    Display.DrawText(78, 2, computerScore, 2);

    Display.FillRect(0, (int)playerY, PaddleWidth, PaddleHeight);
    Display.FillRect(Display.Width - PaddleWidth, (int)computerY, PaddleWidth, PaddleHeight);
    Display.FillRect((int)ballX, (int)ballY, BallSize, BallSize);
}

// Zwraca true, gdy gramy dalej, a false, gdy gracz wraca do menu.
bool Pause()
{
    DrawGame();
    Display.SetColor(0);
    Display.FillRect(24, 22, 80, 22);
    Display.SetColor(1);
    Display.DrawRect(24, 22, 80, 22);
    Display.DrawText(46, 29, "PAUZA");
    Display.Show();

    while (true)
    {
        if (Input.OkPressed) return true;
        if (Input.LeftPressed) return false;
        Thread.Sleep(20);
    }
}

void ShowResult()
{
    bool won = playerScore > computerScore;

    Display.Clear();
    Display.DrawText(won ? 16 : 10, 10, won ? "WYGRANA!" : "PRZEGRANA", 2);
    Display.DrawText(52, 34, $"{playerScore} : {computerScore}");
    Display.DrawText(37, 52, "OK: Menu");
    Display.Show();

    Sound.Beep(won ? 1800 : 200, 400);

    while (!Input.OkPressed && !Input.LeftPressed) Thread.Sleep(20);
}
