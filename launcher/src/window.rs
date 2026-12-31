// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
use crate::account;
use crate::desktop;
use crate::launch;
use crate::metal::Metal;
use crate::paths;
use crate::process;
use crate::versions::{self, Version};
use crate::xbox;
use eframe::egui::{self, Align2, Color32, FontData, FontDefinitions, FontFamily, FontId, Rect, Sense, Stroke, StrokeKind, Ui, Vec2, pos2, vec2};
use std::process::Command;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Arc, Mutex, MutexGuard};
use std::thread;
use std::time::Duration;
const WIDTH: f32 = 860.0;
const HEIGHT: f32 = 500.0;
const LEFT: f32 = 40.0;
const EDGE: f32 = 340.0;
const COLUMN: f32 = 316.0;
const BASE: Color32 = Color32::from_rgb(17, 18, 19);
const RAISED: Color32 = Color32::from_rgb(34, 36, 37);
const LIFTED: Color32 = Color32::from_rgb(48, 50, 51);
const HOVER: Color32 = Color32::from_rgb(62, 64, 65);
const INK: Color32 = Color32::from_rgb(241, 241, 239);
const SOFT: Color32 = Color32::from_rgb(201, 202, 200);
const QUIET: Color32 = Color32::from_rgb(152, 154, 155);
const WARN: Color32 = Color32::from_rgb(240, 160, 124);
const RADIUS: f32 = 10.0;
#[derive(Default)]
struct State {
    busy: bool,
    text: String,
    progress: f32,
    error: String,
    notes: Vec<String>,
    code: Option<(String, String)>,
    versions: Vec<Version>,
    microsoft: bool,
    xbox: bool,
    name: Option<String>,
    installed: Vec<String>,
    running: bool,
}
#[derive(Clone, Copy, PartialEq)]
enum Page {
    Home,
    Settings,
    Versions,
}
struct Window {
    state: Arc<Mutex<State>>,
    cancel: Arc<AtomicBool>,
    selected: String,
    page: Page,
    metal: Option<Metal>,
    logo: Option<egui::TextureHandle>,
    phase: f32,
}
fn lock(state: &Mutex<State>) -> MutexGuard<'_, State> {
    state.lock().unwrap_or_else(|error| error.into_inner())
}
fn refresh(state: &Mutex<State>) {
    let microsoft = account::microsoft();
    let signed = xbox::signed_in();
    let name = xbox::name();
    let running = process::game().is_some();
    let mut current = lock(state);
    current.installed = current.versions.iter().map(|version| version.name.clone()).chain([versions::SUPPORTED.to_string()]).filter(|name| versions::installed(name)).collect();
    current.microsoft = microsoft;
    current.xbox = signed;
    current.name = name;
    current.running = running;
}
fn text(ui: &Ui, place: Vec2, align: Align2, strong: bool, size: f32, color: Color32, value: &str) -> Rect {
    let family = if strong { FontFamily::Name("strong".into()) } else { FontFamily::Proportional };
    ui.painter().text(ui.max_rect().min + place, align, value, FontId::new(size, family), color)
}
fn wrapped(ui: &Ui, place: Vec2, width: f32, color: Color32, value: &str) {
    let galley = ui.painter().layout(value.into(), FontId::proportional(15.0), color, width);
    ui.painter().galley(ui.max_rect().min + place, galley, color);
}
fn area(place: Vec2, size: Vec2, ui: &Ui) -> Rect {
    Rect::from_min_size(ui.max_rect().min + place, size)
}
fn press(ui: &Ui, name: &str, rect: Rect) -> (egui::Response, f32) {
    let response = ui.interact(rect, ui.scope_id().with(name), Sense::click());
    let lift = ui.ctx().animate_bool_with_time(response.id, response.hovered(), 0.14);
    if response.hovered() {
        ui.ctx().set_cursor_icon(egui::CursorIcon::PointingHand);
    }
    if response.has_focus() {
        ui.painter().rect_stroke(rect.expand(3.0), RADIUS + 3.0, Stroke::new(1.5, SOFT), StrokeKind::Inside);
    }
    (response, lift)
}
fn button(ui: &Ui, name: &str, rect: Rect, label: &str, primary: bool) -> bool {
    let (response, lift) = press(ui, name, rect);
    let shrink = if response.is_pointer_button_down_on() { 1.0 } else { 0.0 };
    let (fill, ink) = if primary { (Color32::from_rgb(232, 232, 228).lerp_to_gamma(Color32::WHITE, lift), BASE) } else { (LIFTED.lerp_to_gamma(HOVER, lift), INK) };
    plate(ui, rect.shrink(shrink), label, fill, ink);
    response.clicked()
}
fn plate(ui: &Ui, rect: Rect, label: &str, fill: Color32, ink: Color32) {
    ui.painter().rect_filled(rect, RADIUS, fill);
    ui.painter().text(rect.center(), Align2::CENTER_CENTER, label, FontId::new(18.0, FontFamily::Name("strong".into())), ink);
}
fn link(ui: &Ui, name: &str, right: Vec2, label: &str) -> bool {
    let size = ui.painter().layout_no_wrap(label.into(), FontId::proportional(15.0), SOFT).size();
    let (response, lift) = press(ui, name, area(right - vec2(size.x + 8.0, 6.0), size + vec2(16.0, 12.0), ui));
    let shown = text(ui, right, Align2::RIGHT_TOP, false, 15.0, SOFT.lerp_to_gamma(Color32::WHITE, lift), label);
    if lift > 0.0 {
        ui.painter().hline(shown.x_range(), shown.bottom(), Stroke::new(1.0, INK.gamma_multiply(lift)));
    }
    response.clicked()
}
fn open(address: &str) {
    if address.starts_with("https://") {
        if let Ok(mut child) = Command::new("xdg-open").arg(address).spawn() {
            thread::spawn(move || child.wait());
        }
    }
}
impl Window {
    fn work(&self, context: &egui::Context, label: &str, task: impl FnOnce(&(dyn Fn(&str, f32) + Sync)) -> Result<Vec<String>, String> + Send + 'static) {
        let state = self.state.clone();
        let context = context.clone();
        {
            let mut current = lock(&state);
            if current.busy {
                return;
            }
            current.busy = true;
            current.text = label.into();
            current.progress = 0.0;
            current.error.clear();
            current.notes.clear();
        }
        thread::spawn(move || {
            let report = |text: &str, value: f32| {
                let mut current = lock(&state);
                current.text = text.into();
                current.progress = value;
                context.request_repaint();
            };
            let result = task(&report);
            refresh(&state);
            let mut current = lock(&state);
            current.busy = false;
            current.code = None;
            match result {
                Ok(notes) => current.notes = notes,
                Err(error) => current.error = error,
            }
            context.request_repaint();
        });
    }
    fn microsoft(&self, context: &egui::Context, signed: bool) {
        self.work(context, if signed { "Signing out" } else { "Finish signing in in the Microsoft window" }, move |report| {
            crate::engine::ensure(report)?;
            if signed {
                return account::sign_out().map(|_| Vec::new());
            }
            report("Finish signing in in the Microsoft window", 0.0);
            account::sign_in().map(|_| Vec::new())
        });
    }
    fn xbox(&self, context: &egui::Context, signed: bool) {
        let state = self.state.clone();
        let cancel = self.cancel.clone();
        cancel.store(false, Ordering::Relaxed);
        if signed {
            xbox::sign_out();
            refresh(&state);
            return;
        }
        self.work(context, "Asking Microsoft for a code", move |report| {
            let code = xbox::begin()?;
            lock(&state).code = Some((code.user.clone(), code.address.clone()));
            report("Waiting for you to enter the code", 0.0);
            xbox::finish(&code, &|| cancel.load(Ordering::Relaxed)).map(|_| Vec::new())
        });
    }
    fn play(&self, context: &egui::Context, installed: bool) {
        let name = self.selected.clone();
        let version = lock(&self.state).versions.iter().find(|version| version.name == name).cloned();
        self.work(context, if installed { "Preparing Minecraft" } else { "Preparing the download" }, move |report| {
            if installed {
                return launch::launch(&name, report).map(|started| started.notes);
            }
            crate::engine::ensure(report)?;
            versions::install(&version.ok_or("That version is not available")?, report).map(|_| Vec::new())
        });
    }
    fn heading(&mut self, ui: &Ui, title: &str, back: Page) {
        text(ui, vec2(LEFT, 92.0), Align2::LEFT_TOP, false, 20.0, INK, title);
        if link(ui, "back", vec2(EDGE, 96.0), "Back") {
            self.page = back;
        }
    }
    fn message(&self, ui: &Ui, top: f32) {
        let state = lock(&self.state);
        if state.error.is_empty() {
            wrapped(ui, vec2(LEFT, top), EDGE - LEFT, QUIET, &state.notes.join(". "));
        } else {
            wrapped(ui, vec2(LEFT, top), EDGE - LEFT, WARN, &state.error);
        }
    }
    fn settings(&mut self, ui: &Ui) {
        let (running, microsoft, xbox, name, listed) = {
            let state = lock(&self.state);
            (state.running, state.microsoft, state.xbox, state.name.clone(), !state.versions.is_empty())
        };
        let account = |signed: bool| if signed { "Sign out" } else { "Sign in" };
        let xbox_name = name.filter(|_| xbox).unwrap_or_else(|| if xbox { "Signed in" } else { "Signed out" }.into());
        let rows = [
            ("Minecraft version", self.selected.clone(), if listed && !running { "Change" } else { "" }),
            ("Microsoft", if microsoft { "Signed in" } else { "Signed out" }.into(), account(microsoft)),
            ("Xbox Live", xbox_name, account(xbox)),
        ];
        self.heading(ui, "Settings", Page::Home);
        for (index, (title, value, action)) in rows.iter().enumerate() {
            let top = 136.0 + index as f32 * 64.0;
            if index > 0 {
                ui.painter().rect_filled(area(vec2(LEFT, top), vec2(EDGE - LEFT, 1.0), ui), 0.0, RAISED);
            }
            text(ui, vec2(LEFT, top + 12.0), Align2::LEFT_TOP, false, 16.0, INK, title);
            text(ui, vec2(LEFT, top + 34.0), Align2::LEFT_TOP, false, 15.0, QUIET, value);
            if action.is_empty() || !link(ui, title, vec2(EDGE, top + 23.0), action) {
                continue;
            }
            match index {
                0 => self.page = Page::Versions,
                1 => self.microsoft(ui.ctx(), microsoft),
                _ => self.xbox(ui.ctx(), xbox),
            }
        }
        self.message(ui, 344.0);
    }
    fn picker(&mut self, ui: &mut Ui) {
        let (installed, list) = {
            let state = lock(&self.state);
            (state.installed.clone(), state.versions.iter().map(|version| version.name.clone()).collect::<Vec<_>>())
        };
        let column = area(vec2(LEFT - 12.0, 128.0), vec2(COLUMN, 332.0), ui);
        self.heading(ui, "Choose a version", Page::Settings);
        ui.scope_builder(egui::UiBuilder::new().max_rect(column), |ui| {
            ui.spacing_mut().item_spacing.y = 4.0;
            ui.spacing_mut().scroll = egui::style::ScrollStyle { dormant_background_opacity: 0.0, active_background_opacity: 0.0, interact_background_opacity: 0.0, ..egui::style::ScrollStyle::thin() };
            egui::ScrollArea::vertical().auto_shrink(false).show(ui, |ui| {
                for name in list {
                    let (row, _) = ui.allocate_exact_size(vec2(COLUMN - 16.0, 36.0), Sense::hover());
                    let (response, lift) = press(ui, &name, row);
                    let chosen = if name == self.selected { 1.0 } else { lift * 0.45 };
                    let detail = match (installed.contains(&name), name == versions::SUPPORTED) {
                        (true, true) => "Installed, runs Ferrum",
                        (true, false) => "Installed",
                        (false, true) => "Runs Ferrum",
                        (false, false) => "",
                    };
                    ui.painter().rect_filled(row, 8.0, RAISED.gamma_multiply(chosen));
                    ui.painter().text(row.left_center() + vec2(12.0, 0.0), Align2::LEFT_CENTER, &name, FontId::proportional(16.0), INK);
                    ui.painter().text(row.right_center() - vec2(12.0, 0.0), Align2::RIGHT_CENTER, detail, FontId::proportional(14.0), QUIET);
                    if response.clicked() {
                        self.selected = name;
                        self.page = Page::Home;
                    }
                }
            });
        });
    }
    fn home(&mut self, ui: &Ui) {
        let state = lock(&self.state);
        let installed = state.installed.contains(&self.selected);
        let (busy, running, microsoft) = (state.busy, state.running, state.microsoft);
        let (label, progress) = (state.text.clone(), state.progress);
        drop(state);
        let status = if running { "Press Right Shift in the game for the menu" } else if !microsoft { "Sign in with Microsoft to play" } else if installed && self.selected != versions::SUPPORTED { "Installed, starts without Ferrum" } else if installed { "Installed and ready" } else if self.selected != versions::SUPPORTED { "Not installed, runs without Ferrum" } else { "Not installed yet" };
        text(ui, vec2(LEFT - 3.0, 136.0), Align2::LEFT_TOP, false, 72.0, INK, &self.selected);
        text(ui, vec2(LEFT, 224.0), Align2::LEFT_TOP, false, 17.0, QUIET, status);
        if busy {
            let track = area(vec2(LEFT, 302.0), vec2(256.0, 4.0), ui);
            let shown = ui.ctx().animate_value_with_time(ui.scope_id().with("progress"), progress, 0.25);
            text(ui, vec2(LEFT, 270.0), Align2::LEFT_TOP, false, 17.0, INK, &label);
            if progress > 0.0 {
                ui.painter().rect_filled(track, 2.0, LIFTED);
                ui.painter().rect_filled(Rect::from_min_size(track.min, vec2(256.0 * shown.clamp(0.02, 1.0), 4.0)), 2.0, INK);
                text(ui, vec2(LEFT, 316.0), Align2::LEFT_TOP, false, 15.0, QUIET, &format!("{:.0}%", progress * 100.0));
            }
            return;
        }
        let play = area(vec2(LEFT, 268.0), vec2(168.0, 52.0), ui);
        let action = if !microsoft { "Sign in" } else if installed { "Play" } else { "Install" };
        if running {
            plate(ui, play, "Running", RAISED.gamma_multiply(0.6), QUIET);
        } else if button(ui, "play", play, action, true) {
            if microsoft {
                self.play(ui.ctx(), installed);
            } else {
                self.microsoft(ui.ctx(), false);
            }
        }
        if button(ui, "settings", area(vec2(LEFT + 180.0, 268.0), vec2(120.0, 52.0), ui), "Settings", false) {
            self.page = Page::Settings;
        }
        self.message(ui, 340.0);
    }
    fn code(&self, ui: &Ui, user: &str, address: &str) {
        text(ui, vec2(LEFT, 92.0), Align2::LEFT_TOP, false, 20.0, INK, "Sign in to Xbox Live");
        text(ui, vec2(LEFT - 2.0, 144.0), Align2::LEFT_TOP, false, 52.0, INK, user);
        wrapped(ui, vec2(LEFT, 216.0), 256.0, QUIET, "Enter this code on Microsoft's page. Ferrum continues on its own.");
        if button(ui, "open", area(vec2(LEFT, 280.0), vec2(168.0, 52.0), ui), "Copy and open", true) {
            ui.ctx().copy_text(user.into());
            open(address);
        }
        if link(ui, "cancel", vec2(LEFT + 240.0, 297.0), "Cancel") {
            self.cancel.store(true, Ordering::Relaxed);
        }
    }
}
impl eframe::App for Window {
    fn ui(&mut self, ui: &mut Ui, _: &mut eframe::Frame) {
        let (busy, running, code) = {
            let state = lock(&self.state);
            (state.busy, state.running, state.code.clone())
        };
        let working = busy && code.is_none();
        let heat = ui.ctx().animate_bool_with_time(ui.scope_id().with("heat"), working, 1.6);
        let (step, focused) = ui.input(|input| (input.stable_dt.min(0.1), input.focused));
        let screen = ui.max_rect();
        let moving = !running && (focused || busy);
        ui.painter().rect_filled(screen, 0.0, BASE);
        if moving {
            self.phase += step * (0.018 + heat * 0.07);
            ui.ctx().request_repaint_after(Duration::from_millis(16));
        }
        if let Some(metal) = self.metal {
            metal.paint(ui, screen, self.phase, heat);
        }
        let title = if let Some(logo) = &self.logo {
            ui.painter().image(logo.id(), area(vec2(LEFT, 34.0), vec2(28.0, 28.0), ui), Rect::from_min_max(pos2(0.0, 0.0), pos2(1.0, 1.0)), Color32::WHITE);
            LEFT + 38.0
        } else {
            LEFT
        };
        text(ui, vec2(title, 36.0), Align2::LEFT_TOP, true, 20.0, INK, "Ferrum");
        if let Some((user, address)) = code {
            self.code(ui, &user, &address);
        } else if busy {
            self.home(ui);
        } else {
            match self.page {
                Page::Home => self.home(ui),
                Page::Settings => self.settings(ui),
                Page::Versions => self.picker(ui),
            }
        }
    }
}
fn logo(context: &egui::Context) -> Option<egui::TextureHandle> {
    let mut decoder = png::Decoder::new(std::io::Cursor::new(include_bytes!("../assets/ferrum.png")));
    decoder.set_transformations(png::Transformations::EXPAND | png::Transformations::ALPHA | png::Transformations::STRIP_16);
    let mut reader = decoder.read_info().ok()?;
    let mut pixels = vec![0u8; reader.output_buffer_size()?];
    let info = reader.next_frame(&mut pixels).ok()?;
    let image = egui::ColorImage::from_rgba_unmultiplied([info.width as usize, info.height as usize], &pixels[..info.buffer_size()]);
    Some(context.load_texture("ferrum-logo", image, egui::TextureOptions::LINEAR))
}
fn fonts(context: &egui::Context) {
    let mut fonts = FontDefinitions::default();
    fonts.font_data.insert("medium".into(), Arc::new(FontData::from_static(include_bytes!(concat!(env!("FERRUM_FONTS"), "/Barlow-Medium.ttf")))));
    fonts.font_data.insert("strong".into(), Arc::new(FontData::from_static(include_bytes!(concat!(env!("FERRUM_FONTS"), "/Barlow-SemiBold.ttf")))));
    fonts.families.insert(FontFamily::Proportional, vec!["medium".into()]);
    fonts.families.insert(FontFamily::Name("strong".into()), vec!["strong".into()]);
    fonts.families.insert(FontFamily::Monospace, vec!["medium".into()]);
    context.set_fonts(fonts);
}
pub fn show() -> Result<(), String> {
    let state = Arc::new(Mutex::new(State::default()));
    let missing = launch::requirements();
    let shared = state.clone();
    let icon = eframe::icon_data::from_png_bytes(include_bytes!("../assets/ferrum.png")).map_err(|error| error.to_string())?;
    let viewport = egui::ViewportBuilder::default().with_title("Ferrum").with_app_id("ferrum").with_icon(icon).with_inner_size([WIDTH, HEIGHT]).with_resizable(false);
    paths::prepare()?;
    if let Err(error) = desktop::register() {
        eprintln!("{error}");
    }
    refresh(&state);
    if !missing.is_empty() {
        lock(&state).error = format!("Install these programs first: {}", missing.join(", "));
    }
    let create = move |context: &eframe::CreationContext<'_>| -> Result<Box<dyn eframe::App>, Box<dyn std::error::Error + Send + Sync>> {
        let painter = context.egui_ctx.clone();
        let metal = context.gl.as_ref().and_then(|gl| Metal::new(gl).map_err(|error| eprintln!("{error}")).ok());
        fonts(&painter);
        let logo = logo(&painter);
        thread::spawn(move || {
            match versions::list() {
                Ok(list) => lock(&shared).versions = list,
                Err(error) => lock(&shared).error = error,
            }
            loop {
                refresh(&shared);
                painter.request_repaint();
                thread::sleep(Duration::from_secs(3));
            }
        });
        Ok(Box::new(Window { state, cancel: Arc::new(AtomicBool::new(false)), selected: versions::SUPPORTED.into(), page: Page::Home, metal, logo, phase: 0.0 }))
    };
    eframe::run_native("Ferrum", eframe::NativeOptions { viewport, ..Default::default() }, Box::new(create)).map_err(|error| error.to_string())
}
