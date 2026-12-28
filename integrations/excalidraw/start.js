const ar = location.hash === "#ar";
document.documentElement.lang = ar ? "ar" : "en";
document.documentElement.dir = ar ? "rtl" : "ltr";
const root = document.getElementById("board");
let initialData = null, timer;
const key = "org.danaos.local.whiteboard.v1";
try { initialData = JSON.parse(localStorage.getItem(key)); } catch {}
function onChange(elements, state, files) {
    clearTimeout(timer);
    timer = setTimeout(() => {
        try {
            localStorage.setItem(key, JSON.stringify({elements, files,
                appState: {viewBackgroundColor:state.viewBackgroundColor}}));
        } catch {
            document.title = ar ? "تعذّر الحفظ المحلي. صدّر الرسم إلى ملف" : "Storage full. Export your drawing";
        }
    }, 450);
}
ReactDOM.createRoot(root).render(React.createElement(ExcalidrawLib.Excalidraw,
    {initialData, langCode: ar ? "ar-SA" : "en", onChange, autoFocus:true}));
