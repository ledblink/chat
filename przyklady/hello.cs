using System;
using Display;
using Images;
using Serial;

// Obraz zapisany w kodzie: # to zapalony piksel, kropka to zgaszony
Image heart = {
    ".##...##.",
    "####.####",
    "#########",
    "#########",
    ".#######.",
    "..#####..",
    "...###...",
    "....#...."
};

// To samo jako bajty: 8x8, jeden bit na piksel
byte[] smile = { 0x3C, 0x42, 0xA5, 0x81, 0xA5, 0x99, 0x42, 0x3C };

Display.Clear();
Display.DrawRect(0, 0, Display.Width, Display.Height);
Display.DrawText(16, 10, "SHITBOX", 2);
Display.DrawText(30, 32, "Hello, C#!");
Images.Draw(20, 48, heart);
Images.Draw(60, 48, 8, 8, smile);
Images.Draw(100, 48, heart);
Display.Show();

Serial.WriteLine($"Obraz ma {heart.Width}x{heart.Height} pikseli");
