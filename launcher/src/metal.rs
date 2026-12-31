// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
use eframe::egui::{PaintCallback, Rect, Ui};
use eframe::egui_glow::{CallbackFn, ShaderVersion};
use eframe::glow::{self, HasContext};
use std::sync::Arc;
#[derive(Clone, Copy)]
pub struct Metal {
    program: glow::Program,
    vertices: glow::VertexArray,
}
impl Metal {
    pub fn new(gl: &glow::Context) -> Result<Self, String> {
        let version = ShaderVersion::get(gl);
        if !version.is_new_shader_interface() {
            return Err("This graphics driver is too old for the metal background".into());
        }
        unsafe {
            let program = gl.create_program()?;
            for (kind, source) in [(glow::VERTEX_SHADER, include_str!("metal.vert")), (glow::FRAGMENT_SHADER, include_str!("metal.frag"))] {
                let shader = gl.create_shader(kind)?;
                gl.shader_source(shader, &format!("{}\n{source}", version.version_declaration()));
                gl.compile_shader(shader);
                if !gl.get_shader_compile_status(shader) {
                    return Err(gl.get_shader_info_log(shader));
                }
                gl.attach_shader(program, shader);
                gl.delete_shader(shader);
            }
            gl.link_program(program);
            if !gl.get_program_link_status(program) {
                return Err(gl.get_program_info_log(program));
            }
            Ok(Self { program, vertices: gl.create_vertex_array()? })
        }
    }
    pub fn paint(self, ui: &Ui, rect: Rect, phase: f32, heat: f32) {
        let callback = CallbackFn::new(move |_, painter| unsafe {
            let gl = painter.gl();
            gl.use_program(Some(self.program));
            gl.uniform_1_f32(gl.get_uniform_location(self.program, "phase").as_ref(), phase);
            gl.uniform_1_f32(gl.get_uniform_location(self.program, "heat").as_ref(), heat);
            gl.uniform_2_f32(gl.get_uniform_location(self.program, "size").as_ref(), rect.width(), rect.height());
            gl.bind_vertex_array(Some(self.vertices));
            gl.draw_arrays(glow::TRIANGLES, 0, 3);
        });
        ui.painter().add(PaintCallback { rect, callback: Arc::new(callback) });
    }
}
