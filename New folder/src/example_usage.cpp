#include "../include/GuestReset.h"
#include <iostream>
#include <Windows.h>

int main()
{
    std::wstring msg;
    std::wcout << L"[*] Applying Guest Reset (fast)...\n";

    if (GuestReset::Apply(msg))
    {
        std::wcout << L"[+] " << msg << L"\n";
        Beep(800, 180);
    }
    else
    {
        std::wcout << L"[-] " << msg << L"\n";
        Beep(300, 400);
    }

    system("pause");
    return 0;
}
