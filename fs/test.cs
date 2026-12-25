using System;
using Display;
using Images;
using Serial;

Image heart = {
	".#.#.",
	"#####",
	".###.",
	"..#.."
};

for (int x = 0; x < 100; x += 5)
{
	Display.Clear();
	Images.Draw(x, 30, heart);
	Display.DrawText(0, 0, $"x = {x}");
	Display.Show();
	Thread.Sleep(50);
}

Serial.WriteLine("End");