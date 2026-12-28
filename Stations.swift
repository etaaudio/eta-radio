// The stations: the user's own, and the search in Radio Browser (radio-browser.info), a directory made by its users whose data is in the public domain.
// Its rules: say which app asks, take any of its servers and the next one if that fails, and say when a station is played. SPDX-License-Identifier: MIT
import Foundation

struct Station: Codable, Hashable, Identifiable {
    var id: String   // the directory's
    var name: String, url: URL, place = "", codec = "", kbits = 0

    var sound: String { [codec, kbits > 0 ? "\(kbits) kbit/s" : ""].filter { !$0.isEmpty }.joined(separator: " ") }
    /// "San Diego, California · MP3 128 kbit/s"
    var line: String { [place, sound].filter { !$0.isEmpty }.joined(separator: " · ") }

    static let jazz88 = Station(id: "f8c680d4-bda9-46f7-831c-615c7a144bfa", name: "Jazz 88.3 KSDS", url: URL(string: "https://ksds-ice.streamguys1.com/ksds.mp3")!, place: "San Diego, California", codec: "MP3", kbits: 128)
}

@MainActor final class Stations: ObservableObject {
    static let shared = Stations()
    @Published var mine: [Station] { didSet { UserDefaults.standard.set(try? JSONEncoder().encode(mine), forKey: "stations") } }
    @Published private(set) var found: [Station] = []
    @Published private(set) var says = ""   // why nothing was found
    @Published private(set) var looking = false
    @Published var words = "" { didSet { if words != oldValue { look() } } }
    private var job: Task<Void, Never>?

    init() { mine = UserDefaults.standard.data(forKey: "stations").flatMap { try? JSONDecoder().decode([Station].self, from: $0) } ?? [.jazz88] }

    func has(_ s: Station) -> Bool { mine.contains { $0.id == s.id } }
    func star(_ s: Station) { if has(s) { mine.removeAll { $0.id == s.id } } else { mine.append(s) } }
    /// The one after or before it in the user's own, round and round.
    func beside(_ s: Station, _ by: Int) -> Station? {
        guard !mine.isEmpty else { return nil }
        guard let i = mine.firstIndex(where: { $0.id == s.id }) else { return mine[0] }
        return mine[(i + by + mine.count) % mine.count]
    }

    private func look() {
        job?.cancel(); says = ""
        let w = words.trimmingCharacters(in: .whitespaces)
        guard w.count > 1 else { found = []; looking = false; return }
        looking = true
        job = Task {
            guard (try? await Task.sleep(for: .seconds(0.55))) != nil else { return }   // once the typing rests
            let d = await Directory.ask("json/stations/search", ["name": w, "limit": "100", "order": "clickcount", "reverse": "true", "hidebroken": "true", "is_https": "true"])
            if Task.isCancelled { return }
            found = d.map(Directory.read) ?? []; looking = false
            says = d == nil ? "The station directory didn't answer. Check your internet connection, then try again." : found.isEmpty ? "No station found" : ""
        }
    }
}

enum Directory {
    /// Who asks: the app and its version, nothing about the user.
    static let agent = "ETA-Player/" + (Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String ?? "0")

    /// What ETA can play: MP3, AAC and FLAC in one piece over https. Not HLS, Ogg or Opus.
    static func read(_ d: Data) -> [Station] {
        struct Entry: Decodable { let stationuuid, name: String, url_resolved: String?, url: String?, state: String?, countrycode: String?, codec: String?, bitrate: Int?, hls: Int? }
        var seen = Set<URL>()
        return ((try? JSONDecoder().decode([Entry].self, from: d)) ?? []).compactMap { e in
            guard e.hls != 1, let codec = e.codec?.uppercased(), ["MP3", "AAC", "AAC+", "FLAC"].contains(codec),
                  let u = [e.url_resolved, e.url].compactMap({ $0 }).first(where: { !$0.isEmpty }).flatMap(URL.init), u.scheme == "https", seen.insert(u).inserted else { return nil }
            let name = e.name.split(whereSeparator: \.isWhitespace).joined(separator: " ")
            let land = e.countrycode.flatMap { $0.isEmpty ? nil : Locale(identifier: "en_US").localizedString(forRegionCode: $0) } ?? ""
            return Station(id: e.stationuuid, name: name.isEmpty ? u.host ?? "Station" : name, url: u, place: [e.state ?? "", land].filter { !$0.isEmpty }.joined(separator: ", "), codec: codec, kbits: e.bitrate ?? 0)
        }
    }

    /// The directory counts who listens to what, by station and day.
    static func played(_ s: Station) { Task.detached { _ = await ask("json/url/\(s.id)", [:]) } }

    /// Nil: none of its servers answered.
    static func ask(_ path: String, _ q: [String: String]) async -> Data? {
        for host in await servers().prefix(4) {
            var c = URLComponents(string: "https://\(host)/\(path)")!
            if !q.isEmpty { c.queryItems = q.map { URLQueryItem(name: $0, value: $1) } }
            var r = URLRequest(url: c.url!, timeoutInterval: 11)
            r.setValue(agent, forHTTPHeaderField: "User-Agent")
            if let (d, a) = try? await URLSession.shared.data(for: r), (a as? HTTPURLResponse)?.statusCode == 200 { return d }
            if Task.isCancelled { return nil }
        }
        return nil
    }

    private static let kept = Kept()
    private actor Kept {
        var all: [String] = []
        func get() async -> [String] {
            if all.isEmpty { all = await Task.detached { Directory.names("all.api.radio-browser.info") }.value.shuffled() }
            return all.isEmpty ? ["all.api.radio-browser.info"] : all
        }
    }
    private static func servers() async -> [String] { await kept.get() }

    /// Its servers' names: the addresses of one name, and what each of them is called.
    private static func names(_ of: String) -> [String] {
        var hints = addrinfo(), list: UnsafeMutablePointer<addrinfo>?
        hints.ai_socktype = SOCK_STREAM
        guard getaddrinfo(of, "443", &hints, &list) == 0 else { return [] }
        defer { freeaddrinfo(list) }
        var out = Set<String>()
        for a in sequence(first: list, next: { $0?.pointee.ai_next }).compactMap({ $0 }) {
            var name = [CChar](repeating: 0, count: Int(NI_MAXHOST))
            if getnameinfo(a.pointee.ai_addr, a.pointee.ai_addrlen, &name, socklen_t(name.count), nil, 0, NI_NAMEREQD) == 0 { out.insert(String(cString: name)) }
        }
        return out.filter { $0.hasSuffix(".radio-browser.info") }
    }
}
