// Where the vertices of meshes, lines and shadows go

struct VertexInput {
    @location(0) position: vec3f,
    @location(1) normal: vec3f,
    @location(2) uv: vec2f,
    @location(3) color: vec4f,
    @location(15) nextPosition: vec3f, // see CanvasInstance::toNextShape
}

// The same as CanvasInstance in canvasbackend.h
struct Instance {
    @location(6) model0: vec4f, // the columns of the matrix
    @location(7) model1: vec4f,
    @location(8) model2: vec4f,
    @location(9) model3: vec4f,
    @location(10) tint: vec4f,
    @location(11) glows: vec3f, // glows, halo and fade
    @location(12) firstBone: u32, // of a mesh with bones
    @location(13) material: vec4f, // roughness, metal, cutOut and toNextShape
    @location(14) sway: vec4f, // bottom, height and how easily it bends. The last is cardRadius.
}

fn modelMatrix(instance: Instance) -> mat4x4f {
    return mat4x4f(instance.model0, instance.model1, instance.model2, instance.model3);
}

fn transform(input: VertexInput, instance: Instance, model: mat4x4f) -> Vertex {
    let worldPosition = vec4f(placeInWorld(model, input, instance), 1.0);

    // This keeps normals at a right angle to the surface when the model is stretched. It is
    // the inverse transpose of the model matrix, times its determinant.
    let x = model[0].xyz;
    let y = model[1].xyz;
    let z = model[2].xyz;
    let normalMatrix = mat3x3f(cross(y, z), cross(z, x), cross(x, y));
    let mirrored = dot(x, cross(y, z)) < 0.0;
    var worldNormal = direction(normalMatrix * input.normal) * select(1.0, -1.0, mirrored);
    if (instance.sway.w > 0.0) {
        worldNormal = cardCorner(input.position, input.uv, instance).normal;
    }

    let color = select(input.color, vec4f(1.0, 1.0, 1.0, input.color.a), (settings.flags & 256) != 0);
    return Vertex(settings.viewProjection * worldPosition, worldPosition.xyz, worldNormal, uvOf(input, instance), color * instance.tint, instance.glows, instance.material.xyz, input.color.rgb, cardRadius(instance));
}

@vertex
fn vertexMain(input: VertexInput, instance: Instance) -> Vertex {
    return transform(input, instance, modelMatrix(instance));
}

// For a mesh that bends. Each vertex has a matrix made from the bones that it belongs to.
fn bentMatrix(instance: Instance, boneNumbers: vec4u, weights: vec4f) -> mat4x4f {
    let first = instance.firstBone;
    let bent = weights.x * bones[first + boneNumbers.x] + weights.y * bones[first + boneNumbers.y]
             + weights.z * bones[first + boneNumbers.z] + weights.w * bones[first + boneNumbers.w];
    return modelMatrix(instance) * bent;
}

@vertex
fn skinnedVertexMain(input: VertexInput, instance: Instance, @location(4) boneNumbers: vec4u, @location(5) weights: vec4f) -> Vertex {
    return transform(input, instance, bentMatrix(instance, boneNumbers, weights));
}

// These draw what the light sees, with its view as viewProjection. They only need the depth.
fn placeIn(model: mat4x4f, input: VertexInput, instance: Instance) -> vec4f {
    return settings.viewProjection * vec4f(placeInWorld(model, input, instance), 1.0);
}

@vertex
fn shadowVertexMain(input: VertexInput, instance: Instance) -> @builtin(position) vec4f {
    return placeIn(modelMatrix(instance), input, instance);
}

@vertex
fn skinnedShadowVertexMain(input: VertexInput, instance: Instance, @location(4) boneNumbers: vec4u, @location(5) weights: vec4f) -> @builtin(position) vec4f {
    return placeIn(bentMatrix(instance, boneNumbers, weights), input, instance);
}

// The same for cut-outs, which also need to know what is there
struct CutOutVertex {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
    @location(1) @interpolate(flat) cutOut: f32,
    @location(2) @interpolate(flat) fade: f32,
}

@vertex
fn cutOutShadowVertexMain(input: VertexInput, instance: Instance) -> CutOutVertex {
    return CutOutVertex(placeIn(modelMatrix(instance), input, instance), uvOf(input, instance), instance.material.z, instance.glows.z);
}

@vertex
fn skinnedCutOutShadowVertexMain(input: VertexInput, instance: Instance, @location(4) boneNumbers: vec4u, @location(5) weights: vec4f) -> CutOutVertex {
    return CutOutVertex(placeIn(bentMatrix(instance, boneNumbers, weights), input, instance), uvOf(input, instance), instance.material.z, instance.glows.z);
}

// Lines are a tiny bit closer, so they show on top of the surfaces they are drawn on
@vertex
fn lineVertexMain(input: VertexInput, instance: Instance) -> Vertex {
    var vertex = transform(input, instance, modelMatrix(instance));
    vertex.position.z -= 1e-6 * vertex.position.w;
    return vertex;
}
