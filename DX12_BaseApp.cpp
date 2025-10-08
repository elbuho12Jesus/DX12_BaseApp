#include <DirectXMath.h>
#include "framework.h" // Incluye nuestro encabezado simplificado.

// --- OBJETOS GLOBALES DE DIRECTX 12 ---

// Usamos ComPtr para la gestión automática de memoria.
using Microsoft::WRL::ComPtr;

using namespace DirectX;

// El dispositivo: nuestra interfaz con la tarjeta gráfica.
ComPtr<ID3D12Device> g_device;

// La cola de comandos: enviamos trabajo a la GPU a través de ella.
ComPtr<ID3D12CommandQueue> g_commandQueue;

// El intercambiador de búferes: gestiona los búferes de renderizado para mostrarlos en la ventana.
ComPtr<IDXGISwapChain3> g_swapChain;

// El descriptor heap para los Render Target Views (RTV).
ComPtr<ID3D12DescriptorHeap> g_rtvHeap;

// El búfer de renderizado actual (uno para cada imagen en la swap chain).
ComPtr<ID3D12Resource> g_renderTargets[2]; // Suponemos doble búfer.
int g_frameIndex; // Índice del búfer trasero actual.

// Objetos para grabar comandos.
ComPtr<ID3D12CommandAllocator> g_commandAllocator;
ComPtr<ID3D12GraphicsCommandList> g_commandList;

// Objeto de sincronización (Fence) para saber cuándo la GPU ha terminado.
ComPtr<ID3D12Fence> g_fence;
UINT64 g_fenceValue;
HANDLE g_fenceEvent;

ComPtr<ID3D12RootSignature> g_rootSignature;
ComPtr<ID3D12PipelineState> g_pipelineState;

ComPtr<ID3D12Resource> g_vertexBuffer;
D3D12_VERTEX_BUFFER_VIEW g_vertexBufferView;

ComPtr<ID3D12Resource> g_constantBuffer;
UINT8* g_pCbvDataBegin = nullptr; // Puntero para la actualización
// --- fin Objetos Globales Direct12 ---
// Estructura para definir un vértice. Cada vértice tiene posición y color.
struct Vertex
{
    float position[3]; // Posición en 3D (X, Y, Z)
    float color[4];    // Color (R, G, B, A)
};

// El Input Layout describe a la GPU cómo leer la estructura 'Vertex'
// desde el búfer de vértices.
D3D12_INPUT_ELEMENT_DESC g_inputElementDescs[] =
{
    { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
    { "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 3*sizeof(float), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0}
};
// Código de los Shaders en HLSL
const char* shaderCode = R"(
    // Declaramos un Búfer de Constantes. 'b0' indica que se enlazará
    // al primer registro de búferes de constantes.
    cbuffer ObjectConstants : register(b0)
    {
        float4x4 g_WorldViewProj; // Nuestra matriz WVP de 4x4
    };

    struct PSInput
    {
        float4 position : SV_POSITION;
        float4 color : COLOR;
    };

    // El Vertex Shader ahora transforma la posición
    PSInput VSMain(float4 position : POSITION, float4 color : COLOR)
    {
        PSInput result;

        // Multiplicamos la posición del vértice por la matriz WVP.
        // La función 'mul' es para la multiplicación de matrices.
        result.position = mul(position, g_WorldViewProj);

        result.color = color;
        return result;
    }

    // El Pixel Shader no cambia.
    float4 PSMain(PSInput input) : SV_TARGET
    {
        return input.color;
    }
)";
// Prototipos de nuestras nuevas funciones
void InitD3D(HWND hWnd);
void Render();
void WaitForPreviousFrame();
void Cleanup();
 

// Declaración anticipada de la función que procesará los mensajes de la ventana.
// Le decimos al compilador que esta función existe y la definiremos más abajo.
LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);

// WinMain: El punto de entrada para una aplicación de Windows.
// Es el equivalente a 'main' en una aplicación de consola.
int WINAPI WinMain(
    _In_ HINSTANCE hInstance,      // Manejador de la instancia actual de la aplicación.
    _In_opt_ HINSTANCE hPrevInstance,  // Siempre es NULL en aplicaciones modernas.
    _In_ LPSTR lpCmdLine,            // Argumentos de línea de comandos.
    _In_ int nCmdShow)             // Cómo se debe mostrar la ventana (minimizada, maximizada, etc.).
{
    // 1. Definir y registrar la "clase" de la ventana.
    // No es una clase de C++, sino una plantilla que describe cómo se verá y comportará la ventana.
    WNDCLASSEXW wcex = { 0 }; // Usamos la versión 'W' para Unicode.
    wcex.cbSize = sizeof(WNDCLASSEX);
    wcex.style = CS_HREDRAW | CS_VREDRAW; // Redibuja la ventana si cambia de tamaño horizontal o verticalmente.
    wcex.lpfnWndProc = WndProc; // Asigna nuestra función de manejo de mensajes.
    wcex.hInstance = hInstance;
    wcex.hCursor = LoadCursor(nullptr, IDC_ARROW); // Cursor de flecha estándar.
    wcex.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1); // Fondo de color por defecto.
    wcex.lpszClassName = L"DX12WindowClass"; // Un nombre único para nuestra clase de ventana.

    // Registramos la clase de ventana con el sistema operativo.
    RegisterClassExW(&wcex);

    // 2. Crear la ventana.
    HWND hWnd = CreateWindowW(
        L"DX12WindowClass",                // El nombre de la clase que acabamos de registrar.
        L"Capítulo 2: Aplicación Básica", // El texto que aparecerá en la barra de título.
        WS_OVERLAPPEDWINDOW,              // Estilo de ventana estándar (con botones de minimizar, maximizar, cerrar).
        CW_USEDEFAULT, 0,                 // Posición inicial (x, y) - dejamos que Windows decida.
        1280, 720,                        // Tamaño inicial (ancho, alto).
        nullptr,                          // Ventana padre (ninguna).
        nullptr,                          // Menú (ninguno).
        hInstance,                        // Manejador de la instancia de la aplicación.
        nullptr                           // Datos adicionales (ninguno).
    );

    // Si la creación de la ventana falla, no podemos continuar.
    if (!hWnd)
    {
        return FALSE;
    }
    InitD3D(hWnd); // Inicializamos DirectX
    // 3. Mostrar la ventana.
    ShowWindow(hWnd, nCmdShow);
    UpdateWindow(hWnd);

    // 4. Bucle principal de mensajes.
    // Este es el corazón de la aplicación. Se ejecuta continuamente hasta que recibe la orden de salir.
    MSG msg = { 0 };
    while (msg.message != WM_QUIT)
    {
        // PeekMessage revisa si hay mensajes en la cola sin bloquear la aplicación.
        // Esto es CRUCIAL para los juegos, ya que nos permite actualizar y dibujar
        // la escena en cada fotograma, incluso si no hay mensajes de Windows.
        if (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg); // Traduce mensajes de teclado (ej. WM_KEYDOWN).
            DispatchMessage(&msg);  // Envía el mensaje a nuestra función WndProc.
        }
        else
        {
            // --- AQUÍ IRÁ LA LÓGICA DEL JUEGO ---
            // Por ahora, este bloque está vacío.
            // Más adelante aquí llamaremos a Update() y Draw().
            Render(); // Dibujamos un fotograma en cada iteración.
        }
    }
    WaitForPreviousFrame(); // Esperar a que la GPU termine todo antes de limpiar.
    Cleanup(); // Liberar todos los recursos de DirectX.
    // El programa termina y devuelve el código de salida que recibió con WM_QUIT.
    return (int)msg.wParam;
}


// WndProc: La función de procedimiento de ventana.
// Procesa los mensajes que Windows envía a nuestra ventana.
LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
        // Mensaje que se envía cuando el usuario hace clic en el botón de cerrar (la 'X').
    case WM_DESTROY:
        WaitForPreviousFrame(); // Asegurarse de que la GPU no está usando recursos que vamos a liberar.
        PostQuitMessage(0); // Envía un mensaje WM_QUIT a la cola de mensajes.
        break;

        // Para cualquier otro mensaje que no manejemos, dejamos que Windows lo procese por defecto.
    default:
        return DefWindowProc(hWnd, message, wParam, lParam);
    }
    return 0;
}

// Define las funciones que declaramos antes.

void InitD3D(HWND hWnd)
{
    // --- 1. HABILITAR LA CAPA DE DEPURACIÓN ---
    // Esto es ESENCIAL para el desarrollo. Nos da mensajes de error detallados.
#if defined(_DEBUG)
    {
        ComPtr<ID3D12Debug> debugController;
        if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debugController))))
        {
            debugController->EnableDebugLayer();
        }
    }
#endif

// --- 2. CREAR EL DXGI FACTORY Y EL DISPOSITIVO D3D12 ---
ComPtr<IDXGIFactory4> factory;
CreateDXGIFactory2(DXGI_CREATE_FACTORY_DEBUG, IID_PPV_ARGS(&factory));

// D3D12CreateDevice puede fallar si el hardware no es compatible.
if (FAILED(D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&g_device))))
{
    // Si falla, intenta con un adaptador de software (WARP)
    ComPtr<IDXGIAdapter> warpAdapter;
    factory->EnumWarpAdapter(IID_PPV_ARGS(&warpAdapter));
    D3D12CreateDevice(warpAdapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&g_device));
}

// --- 3. CREAR LA COLA DE COMANDOS ---
D3D12_COMMAND_QUEUE_DESC queueDesc = {};
queueDesc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT; // Para comandos de renderizado
g_device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&g_commandQueue));

// --- 4. CREAR LA SWAP CHAIN ---
DXGI_SWAP_CHAIN_DESC1 swapChainDesc = {};
swapChainDesc.BufferCount = 2; // Doble búfer
swapChainDesc.Width = 1280;
swapChainDesc.Height = 720;
swapChainDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; // Formato de color estándar
swapChainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
swapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
swapChainDesc.SampleDesc.Count = 1;

ComPtr<IDXGISwapChain1> swapChain1;
factory->CreateSwapChainForHwnd(
    g_commandQueue.Get(), // La cola de comandos se usa para sincronizar el flip.
    hWnd,
    &swapChainDesc,
    nullptr,
    nullptr,
    &swapChain1
);
swapChain1.As(&g_swapChain); // Convertimos a la versión más moderna (IDXGISwapChain3)
g_frameIndex = g_swapChain->GetCurrentBackBufferIndex();

// --- 5. CREAR EL DESCRIPTOR HEAP PARA RTVs ---
D3D12_DESCRIPTOR_HEAP_DESC rtvHeapDesc = {};
rtvHeapDesc.NumDescriptors = 2; // Uno para cada búfer
rtvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
rtvHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
g_device->CreateDescriptorHeap(&rtvHeapDesc, IID_PPV_ARGS(&g_rtvHeap));

// --- 6. CREAR LOS RENDER TARGET VIEWS (RTVs) ---
CD3DX12_CPU_DESCRIPTOR_HANDLE rtvHandle(g_rtvHeap->GetCPUDescriptorHandleForHeapStart());
UINT rtvDescriptorSize = g_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

for (UINT n = 0; n < 2; n++)
{
    g_swapChain->GetBuffer(n, IID_PPV_ARGS(&g_renderTargets[n]));
    g_device->CreateRenderTargetView(g_renderTargets[n].Get(), nullptr, rtvHandle);
    rtvHandle.Offset(1, rtvDescriptorSize);
}

// --- 7. CREAR EL ALLOCATOR Y LA LISTA DE COMANDOS ---
g_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&g_commandAllocator));
g_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, g_commandAllocator.Get(), nullptr, IID_PPV_ARGS(&g_commandList));
g_commandList->Close(); // Cerramos la lista, estará lista para ser reseteada y grabar comandos.

// --- NUEVO: SECCIÓN DE PIPELINE PARA EL TRIÁNGULO ---

 // --- 7.A. CREAR LA ROOT SIGNATURE ---
// Describimos el parámetro raíz. En la ranura 0 enlazaremos una Vista de Búfer de Constantes (CBV)
// que corresponde al register(b0) en HLSL.
CD3DX12_ROOT_PARAMETER rootParameters[1];
rootParameters[0].InitAsConstantBufferView(0);
// Creamos la descripción de la Root Signature usando este parámetro.
CD3DX12_ROOT_SIGNATURE_DESC rootSignatureDesc;

rootSignatureDesc.Init(_countof(rootParameters), rootParameters, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);
// Ahora, serializamos y creamos la Root Signature a partir de esta nueva descripción.
ComPtr<ID3DBlob> signature;
ComPtr<ID3DBlob> error;
if (FAILED(D3D12SerializeRootSignature(&rootSignatureDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signature, &error)))
{
    // Si hay un error, puedes inspeccionar el blob 'error' para ver qué pasó.
    // Por ahora, simplemente salimos o lanzamos una excepción.
    if (error)
    {
        OutputDebugStringA((char*)error->GetBufferPointer());
    }
    return; // Salir si falla
}
g_device->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(), IID_PPV_ARGS(&g_rootSignature));

// --- 7.B. COMPILAR Y CREAR SHADERS ---
ComPtr<ID3DBlob> vertexShader;
ComPtr<ID3DBlob> pixelShader;

#if defined(_DEBUG)
UINT compileFlags = D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#else
UINT compileFlags = 0;
#endif
D3DCompile(shaderCode, strlen(shaderCode), nullptr, nullptr, nullptr, "VSMain", "vs_5_0", compileFlags, 0, &vertexShader, nullptr);
D3DCompile(shaderCode, strlen(shaderCode), nullptr, nullptr, nullptr, "PSMain", "ps_5_0", compileFlags, 0, &pixelShader, nullptr);

// --- 7.C. CREAR EL PIPELINE STATE OBJECT (PSO) ---
// El PSO es un objeto inmenso que contiene toda la configuración de la tubería gráfica.
D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc = {};
psoDesc.InputLayout = { g_inputElementDescs, _countof(g_inputElementDescs) };
psoDesc.pRootSignature = g_rootSignature.Get();
psoDesc.VS = CD3DX12_SHADER_BYTECODE(vertexShader.Get());
psoDesc.PS = CD3DX12_SHADER_BYTECODE(pixelShader.Get());
psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
psoDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
psoDesc.DepthStencilState.DepthEnable = FALSE;
psoDesc.DepthStencilState.StencilEnable = FALSE;
psoDesc.SampleMask = UINT_MAX;
psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
psoDesc.NumRenderTargets = 1;
psoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
psoDesc.SampleDesc.Count = 1;
g_device->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&g_pipelineState));

// --- 7.D. CREAR Y SUBIR LOS DATOS DEL TRIÁNGULO ---

// Definimos la geometría en la CPU.
Vertex triangleVertices[] =
{
    { { 0.0f, 0.5f, 0.0f }, { 1.0f, 0.0f, 0.0f, 1.0f } },
    { { 0.5f, -0.5f, 0.0f }, { 0.0f, 1.0f, 0.0f, 1.0f } },
    { { -0.5f, -0.5f, 0.0f }, { 0.0f, 0.0f, 1.0f, 1.0f } }
};
{
    const UINT vertexBufferSize = sizeof(triangleVertices);

    // --- PASO 1: Crear el VertexBuffer final en un DEFAULT HEAP ---
    // Este búfer vivirá en la memoria rápida de la GPU.
    auto defaultHeapProps = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_DEFAULT);
    auto bufferDesc = CD3DX12_RESOURCE_DESC::Buffer(vertexBufferSize);
    g_device->CreateCommittedResource(
        &defaultHeapProps,
        D3D12_HEAP_FLAG_NONE,
        &bufferDesc,
        D3D12_RESOURCE_STATE_COPY_DEST, // ¡Importante! El estado inicial es "destino de copia".
        nullptr,
        IID_PPV_ARGS(&g_vertexBuffer));

    // --- PASO 2: Crear un búfer de subida temporal en un UPLOAD HEAP ---
    ComPtr<ID3D12Resource> uploadBuffer;
    auto uploadHeapProps = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);
    g_device->CreateCommittedResource(
        &uploadHeapProps,
        D3D12_HEAP_FLAG_NONE,
        &bufferDesc, // Usamos la misma descripción de tamaño.
        D3D12_RESOURCE_STATE_GENERIC_READ,
        nullptr,
        IID_PPV_ARGS(&uploadBuffer));

    // --- PASO 3: Copiar los datos de la CPU al búfer de subida ---
    UINT8* pVertexDataBegin;
    CD3DX12_RANGE readRange(0, 0);
    uploadBuffer->Map(0, &readRange, reinterpret_cast<void**>(&pVertexDataBegin));
    memcpy(pVertexDataBegin, triangleVertices, sizeof(triangleVertices));
    uploadBuffer->Unmap(0, nullptr);

    // Crea un allocator y una lista de comandos solo para esta tarea de inicialización.
    ComPtr<ID3D12CommandAllocator> tempCommandAllocator;
    g_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&tempCommandAllocator));
    ComPtr<ID3D12GraphicsCommandList> tempCommandList;
    g_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, tempCommandAllocator.Get(), nullptr, IID_PPV_ARGS(&tempCommandList));

    // Graba los comandos de copia y barrera en la lista TEMPORAL.
    tempCommandList->CopyBufferRegion(g_vertexBuffer.Get(), 0, uploadBuffer.Get(), 0, vertexBufferSize);
    auto barrier = CD3DX12_RESOURCE_BARRIER::Transition(g_vertexBuffer.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER);
    tempCommandList->ResourceBarrier(1, &barrier);
    // Cierra y ejecuta la lista TEMPORAL.
    tempCommandList->Close();
    ID3D12CommandList* ppCommandLists[] = { tempCommandList.Get() };
    g_commandQueue->ExecuteCommandLists(_countof(ppCommandLists), ppCommandLists);
    // --- PASO 7: Espera de forma SÍNCRONA ---
    // Crea un fence local solo para esta espera.
    ComPtr<ID3D12Fence> tempFence;
    g_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&tempFence));
    HANDLE tempEvent = CreateEvent(nullptr, FALSE, FALSE, nullptr);
    // Señala la cola y espera.
    g_commandQueue->Signal(tempFence.Get(), 1);
    tempFence->SetEventOnCompletion(1, tempEvent);
    WaitForSingleObject(tempEvent, INFINITE);
    CloseHandle(tempEvent);
    // Ahora estamos 100% seguros de que la copia en la GPU ha terminado.
    // Los ComPtr de uploadBuffer, tempCommandAllocator, tempCommandList y tempFence se liberarán
    // automáticamente al salir de este bloque de código.
    // Finalmente, creamos la vista del búfer de vértices.
    g_vertexBufferView.BufferLocation = g_vertexBuffer->GetGPUVirtualAddress();
    g_vertexBufferView.StrideInBytes = sizeof(Vertex);
    g_vertexBufferView.SizeInBytes = vertexBufferSize;
}
// --- Fin de la nueva sección ---

// --- Al final de InitD3D, antes de crear el Fence ---

// --- NUEVO: CREAR EL BÚFER DE CONSTANTES ---

// El tamaño debe estar alineado a 256 bytes, es un requisito de hardware.
{
    const UINT constantBufferSize = (sizeof(XMMATRIX) + 255) & ~255;

    auto heapProps = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);
    auto bufferDesc = CD3DX12_RESOURCE_DESC::Buffer(constantBufferSize);
    g_device->CreateCommittedResource(
        &heapProps,
        D3D12_HEAP_FLAG_NONE,
        &bufferDesc,
        D3D12_RESOURCE_STATE_GENERIC_READ,
        nullptr,
        IID_PPV_ARGS(&g_constantBuffer));

    // Mapeamos el búfer una vez y mantenemos el puntero. No necesitamos desmapear
    // un UPLOAD HEAP persistente.
    CD3DX12_RANGE readRange(0, 0);
    g_constantBuffer->Map(0, &readRange, reinterpret_cast<void**>(&g_pCbvDataBegin));
}
// --- 8. CREAR OBJETOS DE SINCRONIZACIÓN (FENCE) ---
g_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&g_fence));
g_fenceValue = 1;
g_fenceEvent = CreateEvent(nullptr, FALSE, FALSE, nullptr);
}

void WaitForPreviousFrame()
{
    // Señalamos un nuevo valor en el fence desde la cola de comandos.
    const UINT64 fence = g_fenceValue;
    g_commandQueue->Signal(g_fence.Get(), fence);
    g_fenceValue++;

    // Esperamos hasta que la GPU alcance este punto.
    if (g_fence->GetCompletedValue() < fence)
    {
        g_fence->SetEventOnCompletion(fence, g_fenceEvent);
        WaitForSingleObject(g_fenceEvent, INFINITE);
    }

    g_frameIndex = g_swapChain->GetCurrentBackBufferIndex();
}

void Cleanup()
{
    // Liberar recursos es importante, pero gracias a ComPtr,
    // la mayoría se liberarán solos cuando salgan del alcance.
    // El cierre del evento es manual.
    CloseHandle(g_fenceEvent);
}

void Render()
{    
    // --- NUEVO: CALCULAR LA MATRIZ WVP ---
    // Matriz de Mundo: rotamos el triángulo con el tiempo.
    static float angle = 0.0f;
    angle += 0.01f; // Pequeño incremento en cada fotograma
    XMMATRIX worldMatrix = XMMatrixRotationY(angle);
    // Matriz de Vista: la cámara está en (0, 0, -5) mirando al origen.
    XMVECTOR eye = { 0.0f, 0.0f, -5.0f, 0.0f };
    XMVECTOR at = { 0.0f, 0.0f, 0.0f, 0.0f };
    XMVECTOR up = { 0.0f, 1.0f, 0.0f, 0.0f };
    XMMATRIX viewMatrix = XMMatrixLookAtLH(eye, at, up);
    // Matriz de Proyección: perspectiva con 45 grados de FOV.
    XMMATRIX projMatrix = XMMatrixPerspectiveFovLH(
        XMConvertToRadians(45.0f),
        1280.0f / 720.0f, // Relación de aspecto
        0.1f,             // Plano cercano
        100.0f            // Plano lejano
    );
    // Combinamos las matrices. ¡OJO! Debemos transponerla antes de enviarla.
    // HLSL espera las matrices en formato "column-major" por defecto.
    XMMATRIX wvpMatrix = worldMatrix * viewMatrix * projMatrix;
    wvpMatrix = XMMatrixTranspose(wvpMatrix);
    // Copiamos la matriz al búfer de constantes que ya está mapeado.
    memcpy(g_pCbvDataBegin, &wvpMatrix, sizeof(wvpMatrix));
    // --- 1. PREPARAR LA LISTA DE COMANDOS ---
    g_commandAllocator->Reset();
    g_commandList->Reset(g_commandAllocator.Get(), g_pipelineState.Get());

    // --- 2. CONFIGURAR EL ESTADO DEL PIPELINE ---
    g_commandList->SetGraphicsRootSignature(g_rootSignature.Get());

    // --- NUEVO: ENLAZAR EL BÚFER DE CONSTANTES ---
    // Le decimos a la GPU dónde encontrar el búfer para este comando de dibujo.
    g_commandList->SetGraphicsRootConstantBufferView(0, g_constantBuffer->GetGPUVirtualAddress());

    D3D12_VIEWPORT viewport = { 0.0f, 0.0f, 1280.0f, 720.0f, 0.0f, 1.0f };
    D3D12_RECT scissorRect = { 0, 0, 1280, 720 };
    g_commandList->RSSetViewports(1, &viewport);
    g_commandList->RSSetScissorRects(1, &scissorRect);

    // --- 3. GRABAR COMANDOS DE DIBUJO ---

    // Transición a RENDER_TARGET
    auto barrierToRT = CD3DX12_RESOURCE_BARRIER::Transition(g_renderTargets[g_frameIndex].Get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);
    g_commandList->ResourceBarrier(1, &barrierToRT);

    CD3DX12_CPU_DESCRIPTOR_HANDLE rtvHandle(g_rtvHeap->GetCPUDescriptorHandleForHeapStart(), g_frameIndex, g_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV));
    g_commandList->OMSetRenderTargets(1, &rtvHandle, FALSE, nullptr);

    const float clearColor[] = { 0.0f, 0.2f, 0.4f, 1.0f };
    g_commandList->ClearRenderTargetView(rtvHandle, clearColor, 0, nullptr);

    g_commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    g_commandList->IASetVertexBuffers(0, 1, &g_vertexBufferView);

    g_commandList->DrawInstanced(3, 1, 0, 0);

    // Transición a PRESENT
    auto barrierToPresent = CD3DX12_RESOURCE_BARRIER::Transition(g_renderTargets[g_frameIndex].Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);
    g_commandList->ResourceBarrier(1, &barrierToPresent);

    // --- 4. EJECUTAR LOS COMANDOS ---
    g_commandList->Close();
    ID3D12CommandList* ppCommandLists[] = { g_commandList.Get() };
    g_commandQueue->ExecuteCommandLists(_countof(ppCommandLists), ppCommandLists);

    // --- 5. PRESENTAR Y SINCRONIZAR ---
    g_swapChain->Present(1, 0);
    WaitForPreviousFrame();
}