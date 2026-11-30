import QtQuick
import QtWebEngine

// Article surface: renders the generated HTML document with QtWebEngine, so
// real dictionaries (arbitrary HTML, tables, images) behave exactly as in
// goldendict-ng. The document itself carries the Aqua palette.
WebEngineView {
    id: web

    property string pageHtml: ""
    // <0 keeps the document's own insets; >=0 overrides the page top padding
    // (used by the scan popup, which has no floating chrome above the article).
    property int pageTopInset: -1

    backgroundColor: Theme.window

    onPageHtmlChanged: {
        if (pageHtml.length > 0)
            loadHtml(pageHtml, "file:///");
    }

    Component.onCompleted: {
        if (pageHtml.length > 0)
            loadHtml(pageHtml, "file:///");
    }

    onLoadingChanged: function (request) {
        if (request.status === WebEngineView.LoadSucceededStatus) {
            if (web.pageTopInset >= 0) {
                const px = web.pageTopInset;
                runJavaScript("(function(){var p=document.querySelector('.page');"
                              + "if(p){p.style.paddingTop='" + px + "px';}})();");
            }
            runJavaScript("document.querySelectorAll('.card').length", function (count) {
                console.log("AQUA-WEB loaded, cards:", count);
            });
        } else if (request.status === WebEngineView.LoadFailedStatus) {
            console.log("AQUA-WEB load failed:", request.errorString);
        }
    }

    // External links leave the app; in-document anchors stay inside.
    onNavigationRequested: function (request) {
        const url = request.url.toString();
        if (url.startsWith("http://") || url.startsWith("https://")) {
            request.action = WebEngineView.IgnoreRequest;
            Qt.openUrlExternally(request.url);
        }
    }

    onNewWindowRequested: function (request) {
        Qt.openUrlExternally(request.requestedUrl);
    }

    function sectionCount() {
        return lookup.sectionNames.length;
    }

    function goSection(index) {
        const script = "(function(){var c=document.querySelectorAll('.card');"
                     + "if(c.length>" + index + "){c[" + index
                     + "].scrollIntoView({behavior:'smooth',block:'start'});}})();";
        runJavaScript(script);
    }

    function scrollBy(dy) {
        runJavaScript("window.scrollTo({top:" + dy + ",behavior:'smooth'});");
    }
}
