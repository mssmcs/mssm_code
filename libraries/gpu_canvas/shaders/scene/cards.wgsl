// Flat pictures of trees that are far away. See FarPicture in canvas3d.h, and flatpictures.h in game3d.

// A vertex of a card, turned to what looks at it. That's the camera, or the light for its shadows.
struct CardCorner {
    place: vec3f, // in the world, without wind
    normal: vec3f,
    uv: vec2f,
}

fn cardCorner(position: vec3f, uv: vec2f, instance: Instance) -> CardCorner {
    const InRow = 4.0; // as in FarPicture
    const Sides = InRow * InRow;
    const Turn = 6.2831853;

    let model = modelMatrix(instance);
    let toViewer = settings.cameraPosition - model[3].xyz;
    let up = direction(model[1].xyz);
    let right = direction(cross(up, toViewer));

    // The picture that was taken from the nearest direction
    let angle = atan2(dot(toViewer, model[0].xyz), dot(toViewer, model[2].xyz));
    let number = round(angle / Turn * Sides + Sides) % Sides;
    let inPictures = vec2f(number % InRow, floor(number / InRow));

    let middle = (model * vec4f(0.0, position.y, 0.0, 1.0)).xyz;
    return CardCorner(middle + (2.0 * uv.x - 1.0) * cardRadius(instance) * right, cross(right, up), (inPictures + uv) / InRow);
}

// In the world. 0 for everything that isn't a card.
fn cardRadius(instance: Instance) -> f32 {
    return instance.sway.w * length(instance.model1.xyz);
}

// Where a place of a mesh is in the world
fn placeInWorld(model: mat4x4f, input: VertexInput, instance: Instance) -> vec3f {
    if (instance.sway.w > 0.0) {
        return swayed(cardCorner(input.position, input.uv, instance).place, instance);
    }
    let position = mix(input.position, input.nextPosition, instance.material.w);
    return swayed((model * vec4f(position, 1.0)).xyz, instance);
}

fn uvOf(input: VertexInput, instance: Instance) -> vec2f {
    if (instance.sway.w > 0.0) {
        return cardCorner(input.position, input.uv, instance).uv;
    }
    return input.uv;
}
