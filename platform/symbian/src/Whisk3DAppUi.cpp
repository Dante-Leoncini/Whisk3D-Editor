/*
 * ==============================================================================
 *  Name        : Whisk3DAppUi.cpp
 *  Part of     : OpenGLEx / Whisk3D
 * ==============================================================================
 */

// INCLUDE FILES
#include "Whisk3DAppUi.h"
#include "w3dnewscene.h"
void DuplicatedObject(); // ObjectMode.cpp compartido
// motor de audio del Core (fwd-decl: evita arrastrar el header del subsistema)
namespace w3dEngine { bool W3dAudioInit(int); void W3dAudioShutdown(); }
#include "Whisk3DContainer.h"
#include <Whisk3D.rsg>
#include "whisk3D.hrh"

#include <eikmenup.h>
#include <avkon.hrh>

#include <aknconsts.h>
#include <apacmdln.h>   // CApaCommandLine: recibir el .w3d al lanzar la app desde un file manager
#include <eikenv.h>     // CEikonEnv::Static(): el AppUi desde el gancho de salir del cartel de cambios
#include <e32std.h>     // RThread / RProcess / User::SetCritical: el vigia del cierre
#include <string>
#include "w3dlog.h"     // el vigia escribe en el log

// LO SIN GUARDAR (main/io/ProjectChanges.h, compartido): al salir con cambios pendientes primero va el
// cartel "Se perderan los cambios en:"; su "Salir sin guardar" / "Guardar y salir" vuelve por el gancho
bool W3dChangesAsk(int action, const std::string& path);
extern void (*W3dChangesExitHook)();
static void ExitConfirmed(){
    CWhisk3DAppUi* ui = static_cast<CWhisk3DAppUi*>(CEikonEnv::Static()->EikAppUi());
    if (ui) ui->Exit();
}
// LA TECLA ROJA: con algo sin guardar, el cartel de los cambios (Guardar y salir / Salir sin guardar / Cancelar); sin
// nada, "Salir de Whisk3D?". Minimizar es la tecla del menu
#include "ViewPorts/PopUp/ConfirmPopup.h"
#include "ViewPorts/PopUp/PhotoTexturePopup.h"
#include "ar/W3dArView.h"
#include "W3dLang.h"
bool W3dChangesDialogOpen();
static void AskExit(){

    if (W3dChangesDialogOpen()) return;                                   // (ya esta preguntando)
    if (confirmPopup && (PopUpBase*)confirmPopup == PopUpActive) return;
    W3dChangesExitHook = ExitConfirmed;
    if (W3dChangesAsk(0 /*W3D_CHANGES_EXIT*/, std::string())) return;  // (hay cambios: el cartel)
    if (!confirmPopup) confirmPopup = new ConfirmPopup();
    confirmPopup->Ask(T("Exit Whisk3D?"), T("Exit"), T("Cancel"), ExitConfirmed, NULL);
    extern bool g_redraw; g_redraw = true;
}

// ---- VIGIA DEL CIERRE ---------------------------------------------------------------------------------------
// Un hilo chico espera a que termine el hilo principal y deja en el log COMO termino: un panic con su categoria y
// numero (KERN-EXEC 3 = acceso a memoria invalida o pila desbordada, USER 47 = heap roto, ...) o la salida normal.
// Sin esto un cierre en el telefono no deja rastro. El principal deja de ser "permanente" del proceso (si lo es, su
// panic mata el proceso entero antes de que el vigia escriba) y el vigia, despues de escribir, termina el proceso
// con el mismo motivo. El log no usa el heap (RFile + buffers en la pila): sirve aunque el heap este roto.
static TThreadId sMainThread;

static TInt WatchdogClose(TAny* /*aNada*/){
    RThread main;
    if (main.Open(sMainThread) != KErrNone) return KErrNone;
    TRequestStatus state;
    main.Logon(state);
    User::WaitForRequest(state);
    const TExitType type = main.ExitType();
    const TInt reason = main.ExitReason();
    const TExitCategoryName category = main.ExitCategory();
    main.Close();
    char cat[KMaxExitCategoryName + 1];
    TInt n = category.Length();
    if (n > KMaxExitCategoryName) n = KMaxExitCategoryName;
    for (TInt i = 0; i < n; i++) cat[i] = (char)category[i];
    cat[n] = 0;
    if (type == EExitPanic) {
        w3dLogfE("[cierre] el hilo principal termino con un PANIC: %s %d", cat, (int)reason);
        w3dLogMemory("al cerrar");
        RProcess().Panic(category, reason);   // el proceso termina igual que antes (el audio sin el principal no sirve)
    } else {
        w3dLogf("[cierre] el hilo principal termino (tipo %d, %s %d)", (int)type, cat, (int)reason);
        w3dLogFlush();
        RProcess().Kill(reason);
    }
    return KErrNone;
}

static void StartWatchdogClose(){
    sMainThread = RThread().Id();
    User::SetCritical(User::ENotCritical);
    RThread watchdog;
    // (pila de 16 KB: el vsnprintf del log; el heap es el del principal: el vigia casi no reserva nada)
    if (watchdog.Create(_L("W3dWatchdogClose"), WatchdogClose, 0x4000, static_cast<RAllocator*>(NULL), NULL) == KErrNone) {
        watchdog.Resume();
        watchdog.Close();
    }
}

// ================= MEMBER FUNCTIONS =======================
//
// ----------------------------------------------------------
// CWhisk3DAppUi::ConstructL
// Symbian 2nd phase constructor can leave.
// ----------------------------------------------------------
//
void CWhisk3DAppUi::ConstructL(){
    BaseConstructL();
    StartWatchdogClose();   // el log dice como termino la app (un panic deja su categoria y numero)
    // cout/cerr -> el log PROPIO (no la terminal/consola). Va ANTES de cargar el proyecto para atrapar cualquier
    // cout de los importadores. En Symbian el std::cout iba a una terminal en pantalla; ahora cae en whisk3d.log.
    { extern void w3dRedirectCoutToLog(); w3dRedirectCoutToLog(); }
    iAppContainer = new (ELeave) CWhisk3DContainer;
    iAppContainer->SetMopParent(this);
    iAppContainer->ConstructL( ClientRect() );
    AddToStackL( iAppContainer );
    // motor de audio del Core: mixer por software + salida CMdaAudioOutputStream (22050 Hz,
    // el mismo rate que la demo de q3rev). Si el device no abre el stream, W3dAudioInit
    // devuelve false y todo queda mudo (no rompe la app).
    w3dEngine::W3dAudioInit(22050);
    W3dChangesExitHook = ExitConfirmed;
}

// Destructor
CWhisk3DAppUi::~CWhisk3DAppUi(){
	w3dLog("[cierre] comienza el cierre de Whisk3D");
	w3dLogFlush();
	w3dEngine::W3dAudioShutdown();   // parar el hilo de audio antes de soltar el resto
	if ( iAppContainer ){
		RemoveFromStack( iAppContainer );
		delete iAppContainer;
	}
	w3dLog("[cierre] termina el cierre de Whisk3D");
	w3dLogFlush();
}

// ------------------------------------------------------------------------------
//  CWhisk3DAppUi::DynInitMenuPaneL
//  This function is called by the EIKON framework just before it displays
//  a menu pane. Its default implementation is empty, and by overriding it,
//  the application can set the state of menu items dynamically according
//  to the state of application data.
// ------------------------------------------------------------------------------
//
enum{
	ObjectMode
};


void CWhisk3DAppUi::DynInitMenuPaneL(TInt /*aResourceId*/, CEikMenuPane* /*aMenuPane*/ ){
    // (sin dimming dinamico: los menus quedaron minimos tras la limpieza S60;
    //  el modelo de objetos viejo que decidia que items mostrar ya no existe)
}

// ----------------------------------------------------
// CWhisk3DAppUi::ProcessCommandParametersL
// abrir un .w3d cuando el file manager (X-plore "abrir con") lanza la app: el framework pasa el nombre del
// documento aca. Lo encolamos en g_projOpenPending (el drain del DrawCallBack lo abre en el primer frame,
// con el stack limpio). Es la via robusta: no todos los lanzamientos pasan por Document::OpenFileL.
// ----------------------------------------------------
//
TBool CWhisk3DAppUi::ProcessCommandParametersL(CApaCommandLine& aCommandLine)
    {
    TPtrC name = aCommandLine.DocumentName();
    if (name.Length() > 0)
        {
        char buf[260];
        TInt n = name.Length() > 259 ? 259 : name.Length();
        for (TInt i = 0; i < n; i++) buf[i] = (char)name[i];
        buf[n] = 0;
        std::string s = buf;
        std::string low = s;
        for (std::string::size_type i = 0; i < low.size(); i++)
            if (low[i] >= 'A' && low[i] <= 'Z') low[i] = (char)(low[i] + 32);
        if (low.size() >= 4 && low.compare(low.size() - 4, 4, ".w3d") == 0)
            {
            extern std::string g_projOpenPending;
            g_projOpenPending = s;
            }
        }
    return CAknAppUi::ProcessCommandParametersL(aCommandLine);
    }

// ----------------------------------------------------
// CWhisk3DAppUi::HandleKeyEventL
// Key event handler
// ----------------------------------------------------
//
TKeyResponse CWhisk3DAppUi::HandleKeyEventL(const TKeyEvent& aKeyEvent, TEventCode aType ){
    if ( iAppContainer->iWhisk3D ){ // (la FSM se retiro: siempre corriendo)
        TUint scan = aKeyEvent.iScanCode;
        { static TInt sLog = 0; if (aType == EEventKeyDown && sLog < 60) { sLog++; w3dLogf("[teclas] appui: scancode %d", (TInt)scan); } }
            
        // Imprimir el código de escaneo para depuración
        /*if (scan != 165){
            HBufC* noteBuf = HBufC::NewLC(100);
            _LIT(KFormatString, "Scan Code: %d\naType: %d");
            noteBuf->Des().Format(KFormatString, scan, aType);			
            iAppContainer->iWhisk3D->DialogAlert(noteBuf);
        }*/

        if (aType == EEventKeyDown) {
			switch(scan){    
                /*case EKeyIncVolume: // Volumen arriba
                    iAppContainer->iWhisk3D->BeginTranslate();
                    return EKeyWasConsumed;
                case EKeyDecVolume: // Volumen abajo
                    iAppContainer->iWhisk3D->BeginTranslate();
                    return EKeyWasConsumed;
                case(162): //volumen arriba
                    iAppContainer->iWhisk3D->BeginTranslate();
                    return EKeyWasNotConsumed;
                case(163): //volumen abajo
                    iAppContainer->iWhisk3D->BeginTranslate();
                    return EKeyWasNotConsumed;*/
                case EStdKeyEscape: // Código estándar para la tecla ESC
                    W3dNewTransformEnd(ETrue); // modelo nuevo // Llama a tu función Cancelar
                    return EKeyWasConsumed;                
                /*case(14): //izquierda
                    //iAppContainer->iWhisk3D->Rotate(1);
                    iAppContainer->iWhisk3D->Tab();
                    return EKeyWasConsumed;
                case(15): //derecha
                    //iAppContainer->iWhisk3D->Rotate(2);
                    iAppContainer->iWhisk3D->Tab();
                    return EKeyWasConsumed;
                case(16): //arriba
                    //iAppContainer->iWhisk3D->NextPos(0,1);
                    iAppContainer->iWhisk3D->Tab();
                    return EKeyWasConsumed;
                case(17): //abajo
                    //iAppContainer->iWhisk3D->NextPos(8,1);
                    iAppContainer->iWhisk3D->Tab();
                    return EKeyWasConsumed;*/     
                case(18): //left Shift
                case(19): //rigth Shift
                    iAppContainer->iWhisk3D->iShiftPressed = ETrue;
                    return EKeyWasConsumed;
                case(22): //left Ctrl
                    iAppContainer->iWhisk3D->iCtrlPressed = ETrue;
                    return EKeyWasConsumed;
                case(20): //left  Alt
                    iAppContainer->iWhisk3D->iAltPressed = ETrue;
                    return EKeyWasConsumed;
                case(1): //Delete
                    W3dNewDeleteActive(); // el del modelo nuevo
                    return EKeyWasConsumed;
                case(49): //1
                    iAppContainer->iWhisk3D->NumericKeyboard(1);
                    return EKeyWasConsumed;
                case(50): //2
                    iAppContainer->iWhisk3D->NumericKeyboard(2);
                    return EKeyWasConsumed;
                case(51): //3
                    iAppContainer->iWhisk3D->NumericKeyboard(3);
                    return EKeyWasConsumed;
                case(52): //4
                    iAppContainer->iWhisk3D->NumericKeyboard(4);
                    return EKeyWasConsumed;
                case(53): //5
                    iAppContainer->iWhisk3D->NumericKeyboard(5);
                    return EKeyWasConsumed;
                case(54): //6
                    iAppContainer->iWhisk3D->NumericKeyboard(6);
                    return EKeyWasConsumed;
                case(55): //7
                    iAppContainer->iWhisk3D->NumericKeyboard(7);
                    return EKeyWasConsumed;
                case(56): //8
                    iAppContainer->iWhisk3D->NumericKeyboard(8);
                    return EKeyWasConsumed;
                case(57): //9
                    iAppContainer->iWhisk3D->NumericKeyboard(9);
                    return EKeyWasConsumed;
                case(48): //0
                    iAppContainer->iWhisk3D->NumericKeyboard(0);
                    return EKeyWasConsumed;
                case(42): //*
                    iAppContainer->iWhisk3D->NumericKeyboard(10);
                    return EKeyWasConsumed;
                case(127): //#
                    iAppContainer->iWhisk3D->NumericKeyboard(11);
                    return EKeyWasConsumed;
                case(226): //camara
                    //iAppContainer->iWhisk3D->Extrude();
                    return EKeyWasConsumed;
                case(196): //llamada
                    iAppContainer->iWhisk3D->ChangeAxis();
                    return EKeyWasConsumed;
                case(71): //G
                    iAppContainer->iWhisk3D->BeginTranslate();
                    return EKeyWasConsumed;
                case(82): //R
                    iAppContainer->iWhisk3D->BeginRotate();
                    return EKeyWasConsumed;
                case(81): //Q
                    W3dNewTransformEnd(ETrue); // modelo nuevo
                    return EKeyWasConsumed;
                case(88): //X
                    iAppContainer->iWhisk3D->EventKeyDown(scan);
                    return EKeyWasConsumed;
                case(3): //Enter
                    W3dNewTransformEnd(EFalse); // modelo nuevo
                    return EKeyWasConsumed;
                case(167): //OK
                    if (W3dNewTransformActive()) W3dNewTransformEnd(EFalse); // confirma el transform en curso
                    else W3dNewToggleEdit(); // OK con malla seleccionada = TAB de PC (entra/sale de Edit Mode)
                    return EKeyWasConsumed;
                // (case 2 / Tab: PressTab viejo retirado)
                /*case(14): //izquierda
                    iAppContainer->iWhisk3D->Tab();
                    return EKeyWasNotConsumed;
                case(15): //derecha
                    iAppContainer->iWhisk3D->Tab();
                    return EKeyWasNotConsumed;
                case(16): //arriba
                    iAppContainer->iWhisk3D->Tab();
                    return EKeyWasNotConsumed;
                case(17): //abajo
                    iAppContainer->iWhisk3D->Tab();
                    return EKeyWasNotConsumed;*/
                case EStdKeyNo: // tecla ROJA "cortar llamada" (end): NO cerrar la app -> consumir
                    return EKeyWasConsumed;
                default:
                    iAppContainer->iWhisk3D->EventKeyDown(scan);
                    return EKeyWasNotConsumed;
			}
		}
        else if (aType == EEventKeyUp) {
            TUint scan = aKeyEvent.iScanCode;
            switch (scan) {                
                /*case(14): //izquierda
                    //if (iAppContainer->iWhisk3D->iShiftPressed) {
                    iAppContainer->iWhisk3D->Tab();
                    return EKeyWasNotConsumed;
                case(15): //derecha
                    iAppContainer->iWhisk3D->Tab();
                    return EKeyWasNotConsumed;
                case(16): //arriba
                    iAppContainer->iWhisk3D->Tab();
                    return EKeyWasNotConsumed;
                case(17): //abajo
                    iAppContainer->iWhisk3D->Tab();
                    return EKeyWasNotConsumed;*/
                case 18: // Left Shift
                case 19: // Right Shift
                    iAppContainer->iWhisk3D->iShiftPressed = EFalse;
                    return EKeyWasConsumed;                    
                case(22): //left Ctrl
                    iAppContainer->iWhisk3D->iCtrlPressed = EFalse;
                    return EKeyWasConsumed;
                case(20): //left  Alt
                    iAppContainer->iWhisk3D->iAltPressed = EFalse;
                    return EKeyWasConsumed;
                case EStdKeyNo: // tecla ROJA (end): no cerrar la app
                    return EKeyWasConsumed;
                default:
                    return EKeyWasNotConsumed;
            }
        }
	}
    return EKeyWasNotConsumed;
}

enum{
	cube, sphere, cylinder, plane, empty, camera,
    cad, light, vertex, circle
};

enum{
	vertexSelect, edgeSelect, faceSelect
};

typedef enum { AnimPosition, AnimRotation, AnimScale };

// ----------------------------------------------------
// CWhisk3DAppUi::HandleCommandL
// Command handler
// ----------------------------------------------------
//
void CWhisk3DAppUi::HandleForegroundEventL( TBool aForeground )
    {
    CAknAppUi::HandleForegroundEventL( aForeground );
    if (!aForeground) {
        W3dPhotoTextureCancel();
        W3dArStop();
    }
    if ( iAppContainer ) iAppContainer->SetFirstPlane( aForeground );
    }

#include <avkon.hrh>   // KAknUidValueEndKeyCloseEvent
void CWhisk3DAppUi::HandleWsEventL( const TWsEvent& aEvent, CCoeControl* aDestination )
    {
    if ( aEvent.Type() == KAknUidValueEndKeyCloseEvent )
        {
        w3dLog("tecla roja: pregunta antes de salir");
        AskExit();
        return;   // (NO al framework: el cerraria la app)
        }
    CAknAppUi::HandleWsEventL( aEvent, aDestination );
    }

void CWhisk3DAppUi::HandleCommandL(TInt aCommand){
    switch ( aCommand )
        {
        case EAknSoftkeyBack:
            iAppContainer->iWhisk3D->SetMouse();
            break;
        case EAknCmdExit:
        case EEikCmdExit:
            {
            w3dLogf("[cierre] comando de salida del sistema: %d", aCommand);
            w3dLogFlush();
            Exit();
            break;
            }
        //nuevos!!!      
        //case EMaterial:
        //    OpenMaterialMenuL();
        //    break;
        // (EViewportBackgroudColor: el fondo lo maneja el Viewport3D nuevo)
        // (los Add del menu S60 se borraron: estan en el desplegable
        // compartido del boton "Add"; el menu Material tambien: el
        // material se edita en el panel de propiedades compartido)
        default:
            break;
        }
    }

// End of File
