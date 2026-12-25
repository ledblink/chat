using System;
using Serial;

// Kalkulator sredniej przez port szeregowy (115200). Ctrl+C konczy.
int sum = 0;
int count = 0;

Serial.WriteLine("Podaj liczbe, pusta linia konczy:");

while (true)
{
    string line = Serial.ReadLine();
    if (line == "") break;

    sum += int.Parse(line);
    count++;
    Serial.WriteLine($"Srednia: {(float)sum / count:F2}");
}

Console.WriteLine($"Podano liczb: {count}");
