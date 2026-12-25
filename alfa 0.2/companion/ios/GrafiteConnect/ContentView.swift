import SwiftUI
import WebKit
import UIKit

struct GrafiteWebView: UIViewRepresentable {
    let url: URL
    func makeUIView(context: Context) -> WKWebView {
        let view = WKWebView()
        view.load(URLRequest(url: url))
        return view
    }
    func updateUIView(_ view: WKWebView, context: Context) {}
}

struct ContentView: View {
    @State private var clipboard = ""
    var body: some View {
        VStack {
            GrafiteWebView(url: URL(string: "http://grafite.local:8080/connect")!)
            HStack {
                Button("Invia appunti") {
                    clipboard = UIPasteboard.general.string ?? ""
                }
                Button("Ricevi appunti") {
                    UIPasteboard.general.string = clipboard
                }
            }
            .padding()
        }
    }
}
