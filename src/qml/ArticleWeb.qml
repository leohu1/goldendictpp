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
        console.log("AQUA-PAGE html=", pageHtml.length);
        if (pageHtml.length > 0)
            loadHtml(pageHtml, "file:///");
    }

    Component.onCompleted: {
        console.log("AQUA-PAGE completed html=", pageHtml.length);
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
            // Test hook (AQUA_CLICK_LINK=gdlookup|entry): click the first matching
            // link to verify in-article navigation without a real mouse.

            if (aqua.autoClickLink.length > 0) {
                const prefix = aqua.autoClickLink;
                runJavaScript("(function(){var as=document.querySelectorAll('a[href]');"
                              + "for(var i=0;i<as.length;i++){var h=as[i].getAttribute('href');"
                              + "if(h && h.indexOf('" + prefix + "')===0){as[i].click();"
                              + "return 'clicked:'+h;}}return 'none';})();",
                              function (r) { console.log("AQUA-CLICK", r); });
            }
        } else if (request.status === WebEngineView.LoadFailedStatus) {
            console.log("AQUA-WEB load failed:", request.errorString);
        }
    }

    // All link handling lives in C++ (AquaApp::resolveArticleLink) so the same
    // rules are unit-testable and shared with the link diagnostics.
    onNavigationRequested: function (request) {
        const link = aqua.resolveArticleLink(request.url.toString());
        const action = link.action;
        console.log("AQUA-NAV", action, link.word ? link.word : "", request.url.toString().substring(0, 120));
        if (action === "word") {
            request.reject();
            lookup.submitWord(link.word);
        } else if (action === "anchor") {
            request.accept(); // let the view scroll to the in-page anchor
        } else if (action === "audio") {
            request.reject();
            dictList.playArticleSound(request.url.toString());
        } else if (action === "external") {
            request.reject();
            Qt.openUrlExternally(request.url);
        } else if (action === "block") {
            request.reject();
        } else {
            request.accept(); // document loads, plain anchors, unhandled relative URLs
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
