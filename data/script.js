if (!!window.EventSource) {
    var source = new EventSource("/events");

    source.addEventListener('open', (e) => {
        console.log("Events connected");
    }, false)

    source.addEventListener("error", (e) => {
        if (e.target.readyState != EventSource.OPEN) {
            console.log("Events Disconnected");
        }
    })

    source.addEventListener("detection", (e) => {
        var detected = JSON.parse(e.data);

        document.getElementById("detected-display").innerText = "Präsenz wurde " + (!detected ? "nicht " : "") + "erkannt."
    })

    source.addEventListener("range", (e) => {
        document.getElementById("distance-display").innerText = e.data
    })
}