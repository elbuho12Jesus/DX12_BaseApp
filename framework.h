#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

// --- NUEVAS INCLUSIONES ---

// Librerías de DirectX 12
#include <d3d12.h>
#include <dxgi1_6.h>
#include <d3dcompiler.h>

// Librerías de ayuda de D3D12. Esto es MUY útil.
// Contiene clases y estructuras que simplifican el código de D3D12.
// Visual Studio debería encontrarlo si el SDK de Windows está bien instalado.
#include "d3dx12.h"

// Librerías estándar de C++ que usaremos
#include <string>
#include <wrl.h> // Para usar ComPtr (Microsoft::WRL::ComPtr)
