use std::{collections::BTreeMap, fs::File, io::BufReader, path::PathBuf, time::Duration};

use crossterm::event::{self, Event, KeyCode, KeyEventKind};
use lofty::prelude::*;
use lofty::probe::Probe;
use ratatui::{prelude::*, widgets::*};
use rodio::{Decoder, OutputStream, OutputStreamHandle, Sink};
use walkdir::WalkDir;

struct Track { path: PathBuf, title: String, artist: String, album: String, no: u32 }

#[derive(Clone)]
enum Node { Root, Albums, Artists, Tracks, Queue, Artist(String), Album(Option<String>, String) }

enum Act { Go(Node), Play(Vec<usize>, usize), Shuffle }

fn scan(root: &str) -> Vec<Track> {
    let mut v = vec![];
    for e in WalkDir::new(root).into_iter().filter_map(Result::ok) {
        let p = e.path();
        let ext = p.extension().and_then(|x| x.to_str()).unwrap_or("").to_lowercase();
        if !["mp3", "flac", "ogg", "wav", "m4a"].contains(&ext.as_str()) { continue; }
        let (mut title, mut artist, mut album, mut no) =
            (String::new(), "Unknown Artist".to_string(), "Unknown Album".to_string(), 0u32);
        if let Some(f) = Probe::open(p).ok().and_then(|x| x.read().ok()) {
            if let Some(t) = f.primary_tag().or_else(|| f.first_tag()) {
                if let Some(x) = t.title() { title = x.to_string(); }
                if let Some(x) = t.artist() { artist = x.to_string(); }
                if let Some(x) = t.album() { album = x.to_string(); }
                no = t.track().unwrap_or(0);
            }
        }
        if title.is_empty() {
            title = p.file_stem().and_then(|s| s.to_str()).unwrap_or("?").to_string();
        }
        v.push(Track { path: p.to_path_buf(), title, artist, album, no });
    }
    v
}

fn names(lib: &[Track], f: impl Fn(&Track) -> &str) -> Vec<String> {
    let mut m = BTreeMap::new();
    for t in lib { m.entry(f(t).to_lowercase()).or_insert_with(|| f(t).to_string()); }
    m.into_values().collect()
}

fn tracks_where(lib: &[Track], pred: impl Fn(&Track) -> bool) -> Vec<usize> {
    let mut v: Vec<usize> = (0..lib.len()).filter(|&i| pred(&lib[i])).collect();
    v.sort_by(|&a, &b| (lib[a].no, lib[a].title.to_lowercase()).cmp(&(lib[b].no, lib[b].title.to_lowercase())));
    v
}

fn play_list(lib: &[Track], q: Vec<usize>, label: impl Fn(&Track) -> String) -> Vec<(String, Act)> {
    q.iter().enumerate().map(|(pos, &i)| (label(&lib[i]), Act::Play(q.clone(), pos))).collect()
}

fn items(lib: &[Track], n: &Node, queue: &[usize]) -> Vec<(String, Act)> {
    match n {
        Node::Root => vec![
            ("albums/".into(), Act::Go(Node::Albums)),
            ("artists/".into(), Act::Go(Node::Artists)),
            ("tracks/".into(), Act::Go(Node::Tracks)),
            ("queue/".into(), Act::Go(Node::Queue)),
            ("shuffle".into(), Act::Shuffle),
        ],
        Node::Albums => names(lib, |t| &t.album).into_iter()
            .map(|a| (format!("{a}/"), Act::Go(Node::Album(None, a)))).collect(),
        Node::Artists => names(lib, |t| &t.artist).into_iter()
            .map(|a| (format!("{a}/"), Act::Go(Node::Artist(a)))).collect(),
        Node::Artist(a) => {
            let mut m = BTreeMap::new();
            for t in lib.iter().filter(|t| &t.artist == a) {
                m.entry(t.album.to_lowercase()).or_insert_with(|| t.album.clone());
            }
            m.into_values().map(|al| (format!("{al}/"), Act::Go(Node::Album(Some(a.clone()), al)))).collect()
        }
        Node::Album(a, al) => {
            let q = tracks_where(lib, |t| &t.album == al && a.as_ref().map_or(true, |x| x == &t.artist));
            play_list(lib, q, |t| format!("{:02} {}", t.no, t.title))
        }
        Node::Tracks => {
            let mut q: Vec<usize> = (0..lib.len()).collect();
            q.sort_by_key(|&i| lib[i].title.to_lowercase());
            play_list(lib, q, |t| format!("{} - {}", t.artist, t.title))
        }
        Node::Queue => play_list(lib, queue.to_vec(), |t| format!("{} - {}", t.artist, t.title)),
    }
}

fn node_name(n: &Node) -> String {
    match n {
        Node::Root => String::new(), Node::Albums => "albums".into(), Node::Artists => "artists".into(),
        Node::Tracks => "tracks".into(), Node::Queue => "queue".into(),
        Node::Artist(a) => a.clone(), Node::Album(_, a) => a.clone(),
    }
}

struct Player { _s: OutputStream, h: OutputStreamHandle, sink: Option<Sink>, queue: Vec<usize>, pos: usize, paused: bool }

impl Player {
    fn play_at(&mut self, lib: &[Track], pos: usize) {
        if let Some(s) = self.sink.take() { s.stop(); }
        self.pos = pos;
        let Some(&i) = self.queue.get(pos) else { return };
        let Ok(f) = File::open(&lib[i].path) else { return };
        let Ok(d) = Decoder::new(BufReader::new(f)) else { return };
        let Ok(s) = Sink::try_new(&self.h) else { return };
        s.append(d);
        self.sink = Some(s);
        self.paused = false;
    }
    fn tick(&mut self, lib: &[Track]) {
        let done = self.sink.as_ref().map_or(false, |s| s.empty());
        if done && !self.paused {
            if self.pos + 1 < self.queue.len() { let p = self.pos + 1; self.play_at(lib, p); } else { self.sink = None; }
        }
    }
    fn toggle(&mut self) {
        if let Some(s) = &self.sink {
            if self.paused { s.play() } else { s.pause() }
            self.paused = !self.paused;
        }
    }
}

fn shuffled(n: usize) -> Vec<usize> {
    let mut v: Vec<usize> = (0..n).collect();
    let mut x = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_nanos() as u64).unwrap_or(88172645463325252) | 1;
    for i in (1..n).rev() {
        x ^= x << 13; x ^= x >> 7; x ^= x << 17;
        v.swap(i, (x % (i as u64 + 1)) as usize);
    }
    v
}

fn main() -> std::io::Result<()> {
    let root = std::env::args().nth(1).unwrap_or_else(|| format!("{}\\Music", std::env::var("USERPROFILE").unwrap_or_default()));
    let lib = scan(&root);
    let (s, h) = OutputStream::try_default().expect("no audio device");
    let mut pl = Player { _s: s, h, sink: None, queue: vec![], pos: 0, paused: false };
    let mut stack: Vec<(Node, usize)> = vec![(Node::Root, 0)];
    let (mut filter, mut typing) = (String::new(), false);
    let mut term = ratatui::init();

    loop {
        pl.tick(&lib);
        let node = stack.last().unwrap().0.clone();
        let mut vis = items(&lib, &node, &pl.queue);
        if !filter.is_empty() {
            let f = filter.to_lowercase();
            vis.retain(|(l, _)| l.to_lowercase().contains(&f));
        }
        let sel = stack.last().unwrap().1.min(vis.len().saturating_sub(1));
        stack.last_mut().unwrap().1 = sel;

        let segs: Vec<String> = stack.iter().skip(1).map(|(n, _)| node_name(n)).collect();
        let prompt = if segs.is_empty() { "Root/>".to_string() } else { format!("Root/{}>", segs.join("/")) };
        let typed = if filter.is_empty() && !typing { String::new() } else { format!(" /{filter}{}", if typing { "_" } else { "" }) };
        let status = match pl.queue.get(pl.pos).filter(|_| pl.sink.is_some()) {
            Some(&i) => format!("{} {} - {}  [{}/{}]", if pl.paused { "||" } else { ">" }, lib[i].artist, lib[i].title, pl.pos + 1, pl.queue.len()),
            None => format!("{} tracks | j/k move  enter open  bksp back  / filter  space pause  n/p skip  q quit", lib.len()),
        };
        term.draw(|f| {
            let a = Layout::vertical([Constraint::Length(1), Constraint::Min(1), Constraint::Length(1)]).split(f.area());
            let light = Color::Rgb(170, 255, 210);
            f.render_widget(Paragraph::new(Line::from(vec![
                Span::styled(prompt.as_str(), Style::new().fg(light).add_modifier(Modifier::BOLD)),
                Span::styled(typed.as_str(), Style::new().fg(Color::Rgb(235, 245, 240))),
            ])), a[0]);
            let li: Vec<ListItem> = vis.iter().map(|(l, _)| ListItem::new(l.as_str())).collect();
            let mut st = ListState::default().with_selected(Some(sel));
            f.render_stateful_widget(List::new(li).highlight_symbol("> ").highlight_style(Style::new().fg(Color::Black).bg(light).add_modifier(Modifier::BOLD)), a[1], &mut st);
            f.render_widget(Paragraph::new(status.as_str()).style(Style::new().fg(Color::Rgb(150, 190, 175))), a[2]);
        })?;

        if !event::poll(Duration::from_millis(250))? { continue; }
        let Event::Key(k) = event::read()? else { continue };
        if k.kind != KeyEventKind::Press { continue; }
        if typing {
            match k.code {
                KeyCode::Enter => typing = false,
                KeyCode::Esc => { typing = false; filter.clear(); }
                KeyCode::Backspace => { filter.pop(); }
                KeyCode::Char(c) => filter.push(c),
                _ => {}
            }
            continue;
        }
        match k.code {
            KeyCode::Char('q') => break,
            KeyCode::Char('/') => typing = true,
            KeyCode::Esc => filter.clear(),
            KeyCode::Char('j') | KeyCode::Down => { let l = stack.last_mut().unwrap(); l.1 = (l.1 + 1).min(vis.len().saturating_sub(1)); }
            KeyCode::Char('k') | KeyCode::Up => { let l = stack.last_mut().unwrap(); l.1 = l.1.saturating_sub(1); }
            KeyCode::Char('g') | KeyCode::Home => stack.last_mut().unwrap().1 = 0,
            KeyCode::Char('G') | KeyCode::End => stack.last_mut().unwrap().1 = vis.len().saturating_sub(1),
            KeyCode::Backspace | KeyCode::Char('h') | KeyCode::Left => { if stack.len() > 1 { stack.pop(); filter.clear(); } }
            KeyCode::Char(' ') => pl.toggle(),
            KeyCode::Char('n') => if pl.pos + 1 < pl.queue.len() { let p = pl.pos + 1; pl.play_at(&lib, p); },
            KeyCode::Char('p') => if pl.pos > 0 { let p = pl.pos - 1; pl.play_at(&lib, p); },
            KeyCode::Enter | KeyCode::Char('l') | KeyCode::Right => {
                if let Some((_, act)) = vis.into_iter().nth(sel) {
                    match act {
                        Act::Go(n) => { stack.push((n, 0)); filter.clear(); }
                        Act::Play(q, i) => { pl.queue = q; pl.play_at(&lib, i); }
                        Act::Shuffle => { pl.queue = shuffled(lib.len()); pl.play_at(&lib, 0); }
                    }
                }
            }
            _ => {}
        }
    }
    ratatui::restore();
    Ok(())
}
