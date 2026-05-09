import numpy as np
from tokenizers import Tokenizer

from client import RemoteInferenceClient

def create_tokenizer():
    tokenizer = Tokenizer.from_pretrained("SamLowe/roberta-base-go_emotions")
    params = {**tokenizer.padding, "length": None}
    tokenizer.enable_padding(**params)
    return tokenizer

def build_inputs(tokenizer, sentences):
    tokens_obj = tokenizer.encode_batch(sentences)
    return {
        "input_ids": np.array([t.ids for t in tokens_obj], dtype=np.int64),
        "attention_mask": np.array([t.attention_mask for t in tokens_obj], dtype=np.int64),
    }

def interpret_results(logits):
    def sigmoid(x):
        return 1.0 / (1.0 + np.exp(-x))
    labels = ['admiration', 'amusement', 'anger', 'annoyance', 'approval', 'caring', 'confusion', 'curiosity', 'desire', 'disappointment', 'disapproval', 'disgust', 'embarrassment', 'excitement', 'fear', 'gratitude', 'grief', 'joy', 'love', 'nervousness', 'optimism', 'pride', 'realization', 'relief', 'remorse', 'sadness', 'surprise', 'neutral']
    model_outputs = sigmoid(logits)
    for probas in model_outputs:
        top_result_index = np.argmax(probas)
        print(labels[top_result_index], "with score:", probas[top_result_index])

def main():
    remote_inference_client = RemoteInferenceClient(client_name="client1")
    tokenizer = create_tokenizer()

    while True:
        sentences = []
        while True:
            sentence = input()
            if sentence == "":
                break
            sentences.append(sentence)
        
        inputs = build_inputs(tokenizer, sentences)

        logits = remote_inference_client.infer(inputs)["logits"]
        interpret_results(logits)
        print()

if __name__ == "__main__":
    main()
