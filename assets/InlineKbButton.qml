import bb.cascades 1.4

// One inline-keyboard button (bot buttons). Cascades has no Repeater, so the
// message delegate instantiates a fixed set of these and binds `button` to
// each entry of the message's flat inlineButtons list; empty slots hide.
Container {
    id: kbRoot
    property variant button
    signal tapped(string kind, string data)

    visible: kbRoot.button ? true : false
    topMargin: 6
    horizontalAlignment: HorizontalAlignment.Fill
    background: Color.create("#1d3350")
    layout: DockLayout {
    }

    Label {
        text: kbRoot.button ? kbRoot.button.text : ""
        horizontalAlignment: HorizontalAlignment.Center
        verticalAlignment: VerticalAlignment.Center
        topMargin: 13
        bottomMargin: 13
        leftMargin: 10
        rightMargin: 10
        multiline: false
        textStyle.color: Color.create("#8fc0ff")
        textStyle.fontSize: FontSize.Small
    }

    ImageButton {
        defaultImageSource: "asset:///icons/transparent.png"
        pressedImageSource: "asset:///icons/transparent.png"
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        onClicked: {
            if (kbRoot.button) {
                kbRoot.tapped(kbRoot.button.kind, kbRoot.button.data)
            }
        }
    }
}
